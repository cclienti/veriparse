// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/loop_unrolling.hpp>
#include <veriparse/passes/transformations/param_value.hpp>
#include <veriparse/passes/transformations/ast_replace.hpp>
#include <veriparse/passes/transformations/jump_helpers.hpp>
#include <veriparse/passes/transformations/annotate_declaration.hpp>
#include <veriparse/passes/transformations/expression_evaluation.hpp>
#include <veriparse/passes/transformations/variable_folding.hpp>
#include "implicit_fsm_detail.hpp"
#include <veriparse/passes/analysis/lvalue.hpp>
#include <veriparse/passes/analysis/module.hpp>
#include <veriparse/passes/analysis/statement.hpp>
#include <veriparse/generators/verilog_generator.hpp>
#include <veriparse/logger/logger.hpp>

#include <algorithm>
#include <cctype>
#include <functional>
#include <iterator>
#include <set>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

namespace
{
using Range = std::pair<std::string, std::vector<AST::Node::Ptr>>;

// The value of the loop variable in an iteration, as an index: `g[3]`,
// whatever the size and the base of the constant that holds it.
std::string loop_value_text(const AST::Node::Ptr &value)
{
    if(value->is_node_type(AST::NodeType::IntConstN)) {
        return AST::cast_to<AST::IntConstN>(value)->get_value().str();
    }
    return Generators::VerilogGenerator().render(value);
}

// The same value as a part of an identifier: `m3` for -3, and any character
// an identifier cannot hold replaced.
std::string loop_value_name(const AST::Node::Ptr &value)
{
    std::string name = loop_value_text(value);
    if(!name.empty() && name[0] == '-') {
        name[0] = 'm';
    }
    for(char &c : name) {
        if(!std::isalnum(static_cast<unsigned char>(c)) && c != '_') {
            c = '_';
        }
    }
    return name;
}

bool is_process(const AST::Node::Ptr &node)
{
    switch(node->get_node_type()) {
    case AST::NodeType::Initial:
    case AST::NodeType::Always:
    case AST::NodeType::AlwaysFF:
    case AST::NodeType::AlwaysComb:
    case AST::NodeType::AlwaysLatch:
        return true;
    default:
        return false;
    }
}

std::string print_for_range(const Range &for_range)
{
    std::stringstream ss;
    ss << "{name: " << for_range.first << ", range: [";
    for(uint64_t i = 0; i < for_range.second.size(); ++i) {
        if((i < 4) || (i == for_range.second.size() - 1)) {
            const auto &v = for_range.second[i];
            if(v->is_node_type(AST::NodeType::FloatConst)) {
                ss << AST::cast_to<AST::FloatConst>(v)->get_value();
            }
            if(v->is_node_type(AST::NodeType::IntConstN)) {
                ss << AST::cast_to<AST::IntConstN>(v)->get_value();
            }
            if(i < for_range.second.size() - 1) {
                ss << ", ";
            }
        } else if(i == 4) {
            ss << "... ";
        }
    }
    ss << "]}";

    return ss.str();
}

/// True if @p node contains a jump of type @p jt owned by this loop — i.e. not one
/// nested inside another loop, which owns its own jumps.
bool owns_jump_of(const AST::Node::Ptr &node, AST::NodeType jt)
{
    if(!node) {
        return false;
    }
    if(node->is_node_type(jt)) {
        return true;
    }
    // A nested loop scopes its own break/continue; do not look inside it.
    if(is_loop_statement(node)) {
        return false;
    }
    AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        if(owns_jump_of(child, jt)) {
            return true;
        }
    }
    return false;
}

/// True if @p node carries `(* veriparse_no_unroll *)`: the attribute keeps
/// the loop under it rolled for a downstream behavioural lowering
/// (ADR-0014 §7.2). The parser binds statement attributes structurally, so
/// @p node is the Pragmalist holding the loop.
bool has_no_unroll(const AST::Node::Ptr &node)
{
    if(!node || !node->is_node_type(AST::NodeType::Pragmalist)) {
        return false;
    }
    const auto &pragmas = AST::cast_to<AST::Pragmalist>(node)->get_pragmas();
    if(!pragmas) {
        return false;
    }
    for(const auto &pragma : *pragmas) {
        if(pragma && pragma->get_name() == "veriparse_no_unroll") {
            return true;
        }
    }
    return false;
}

/// If @p s is exactly `if (cond) <jump jt>;` (no else, the then-branch is just the
/// jump), return its condition; otherwise null. This is the shape the structural
/// lowering can turn into a guard.
AST::Node::Ptr conditional_jump_cond(const AST::Node::Ptr &s, AST::NodeType jt)
{
    if(!s->is_node_type(AST::NodeType::IfStatement)) {
        return nullptr;
    }
    const auto &ifs = AST::cast_to<AST::IfStatement>(s);
    if(ifs->get_false_statement()) {
        return nullptr;
    }
    if(is_jump_statement(ifs->get_true_statement(), jt)) {
        return ifs->get_cond();
    }
    return nullptr;
}

/// Build `if (cond) begin end else begin <stmts> end` — the jump's condition kept
/// as-is, the remainder moved to the else branch. This preserves the source's
/// X-propagation: like `if (cond) jump;`, the remainder runs whenever the jump is
/// not taken, including when `cond` is X (a negated guard `if (!cond)` would wrongly
/// skip the remainder on X). Stays synthesizable (no `!==`).
AST::Node::Ptr make_guard_if(const AST::Node::Ptr &cond, AST::Node::ListPtr stmts)
{
    const std::string fn = cond->get_filename();
    const int ln = cond->get_line();
    const auto &ifs = std::make_shared<AST::IfStatement>(fn, ln);
    ifs->set_cond(cond->clone());
    ifs->set_true_statement(std::make_shared<AST::Block>(std::make_shared<AST::Node::List>(), ""));
    ifs->set_false_statement(std::make_shared<AST::Block>(stmts, ""));
    return ifs;
}

/// Lower one jump kind (@p jt) in a statement sequence to structural guards, with
/// no flag variable: `if (c) jump; rest` becomes `if (c) begin end else begin rest
/// end`, and a bare `jump;` drops the rest. @p ok is cleared if a jump appears in a
/// shape too complex to lower this way (nested in a block or a deeper `if`), so the
/// caller can leave the loop intact instead.
AST::Node::ListPtr lower_jump_seq(AST::Node::List::const_iterator it,
                                  AST::Node::List::const_iterator end, AST::NodeType jt, bool &ok)
{
    const auto &result = std::make_shared<AST::Node::List>();
    for(; it != end; ++it) {
        const AST::Node::Ptr &s = *it;

        const AST::Node::Ptr cond = conditional_jump_cond(s, jt);
        if(cond) {
            // Pass the tail as iterators — no per-jump copy of the remaining list.
            const auto &lowered_rest = lower_jump_seq(std::next(it), end, jt, ok);
            if(!ok) {
                return result;
            }
            if(!lowered_rest->empty()) {
                result->push_back(make_guard_if(cond, lowered_rest));
            }
            return result; // the remainder now lives inside the guard
        }

        if(is_jump_statement(s, jt)) {
            return result; // unconditional jump: the rest is unreachable
        }

        if(owns_jump_of(s, jt)) {
            ok = false; // a jump too deeply nested for the flag-free form
            return result;
        }

        result->push_back(s);
    }
    return result;
}

/// Convenience overload lowering a whole statement list.
AST::Node::ListPtr lower_jump_seq(const AST::Node::ListPtr &stmts, AST::NodeType jt, bool &ok)
{
    return lower_jump_seq(stmts->cbegin(), stmts->cend(), jt, ok);
}

/// True if every jump of kind @p jt in the sequence has a shape lower_jump_seq
/// can lower — a bare `jump;` or a top-level `if (cond) jump;`. Statements past a
/// bare jump are unreachable and dropped by the lowering, so they are not checked.
/// Validation only: nothing is built, unlike a discarded lower_jump_seq run.
bool can_lower_jump_seq(const AST::Node::ListPtr &stmts, AST::NodeType jt)
{
    for(const AST::Node::Ptr &s : *stmts) {
        if(is_jump_statement(s, jt)) {
            return true;
        }
        if(conditional_jump_cond(s, jt)) {
            continue; // the remainder goes into the guard's else branch
        }
        if(owns_jump_of(s, jt)) {
            return false; // nested deeper than the flag-free form handles
        }
    }
    return true;
}

/// A loop body's statements as a list: the block's own list, or a single-item
/// list wrapping a bare statement body.
AST::Node::ListPtr body_statement_list(const AST::Node::Ptr &body)
{
    if(body->is_node_type(AST::NodeType::Block)) {
        // An empty block holds no list: give the callers an empty one.
        const auto &held = AST::cast_to<AST::Block>(body)->get_statements();
        return held ? held : std::make_shared<AST::Node::List>();
    }
    const auto &stmts = std::make_shared<AST::Node::List>();
    stmts->push_back(body);
    return stmts;
}

/// True when @p node reads or writes @p name.
bool mentions(const AST::Node::Ptr &node, const std::string &name)
{
    if(!node) {
        return false;
    }
    if(node->is_node_category(AST::NodeType::Identifier) &&
       AST::cast_to<AST::Identifier>(node)->get_name() == name) {
        return true;
    }
    if(node->is_node_type(AST::NodeType::HierLabel) &&
       AST::cast_to<AST::HierLabel>(node)->get_name() == name) {
        return true;
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        if(mentions(child, name)) {
            return true;
        }
    }
    return false;
}

/// The plain variable a for loop steps, or an empty name.
std::string stepped_name(const AST::ForStatement::Ptr &loop)
{
    const auto &pre = loop->get_pre();
    if(!pre || !pre->get_left() || !pre->get_left()->get_var() ||
       !pre->get_left()->get_var()->is_node_category(AST::NodeType::Identifier)) {
        return "";
    }
    return AST::cast_to<AST::Identifier>(pre->get_left()->get_var())->get_name();
}

/// A process or a subroutine: the code a loop index belongs to.
bool is_context(const AST::Node::Ptr &node)
{
    return node->is_node_type(AST::NodeType::Initial) ||
           node->is_node_category(AST::NodeType::Always) ||
           node->is_node_type(AST::NodeType::Function) || node->is_node_type(AST::NodeType::Task);
}

/// Collect in @p out the variables of this scope the target @p node
/// writes: the variable under its selects, each part of a concatenation.
/// A name that carries a hierarchical path or a scope names another
/// variable, and a select or the index of a path only reads.
void collect_local_targets(const AST::Node::Ptr &node, std::vector<std::string> &out)
{
    if(!node) {
        return;
    }
    if(node->is_node_category(AST::NodeType::Identifier)) {
        const auto id = AST::cast_to<AST::Identifier>(node);
        if(!id->get_hier() && !id->get_scope()) {
            out.push_back(id->get_name());
        }
    } else if(node->is_node_category(AST::NodeType::Indirect)) {
        collect_local_targets(AST::cast_to<AST::Indirect>(node)->get_var(), out);
    } else if(node->is_node_category(AST::NodeType::Concat)) {
        if(const auto &parts = AST::cast_to<AST::Concat>(node)->get_list()) {
            for(const AST::Node::Ptr &part : *parts) {
                collect_local_targets(part, out);
            }
        }
    }
}

/// The variables of this scope an assignment target writes.
std::vector<std::string> local_targets(const AST::Lvalue::Ptr &lvalue)
{
    std::vector<std::string> names;
    collect_local_targets(lvalue->get_var(), names);
    return names;
}

/// For each formal of a task or a function, in order, whether the
/// subroutine may write the actual: an output, inout or ref formal,
/// declared in the header or, in the Verilog style, in the body.
std::vector<bool> written_formals(const AST::Node::Ptr &subroutine)
{
    const bool task = subroutine->is_node_type(AST::NodeType::Task);
    const AST::Arg::ListPtr args = task ? AST::cast_to<AST::Task>(subroutine)->get_args()
                                        : AST::cast_to<AST::Function>(subroutine)->get_args();
    const AST::Node::ListPtr stmts =
        task ? AST::cast_to<AST::Task>(subroutine)->get_statements()
             : AST::cast_to<AST::Function>(subroutine)->get_statements();
    std::vector<bool> written;
    if(args && !args->empty()) {
        for(const auto &arg : *args) {
            const auto direction = arg->get_direction();
            written.push_back(direction == AST::Arg::DirectionEnum::OUTPUT ||
                              direction == AST::Arg::DirectionEnum::INOUT ||
                              direction == AST::Arg::DirectionEnum::REF);
        }
    } else if(stmts) {
        for(const auto &stmt : *stmts) {
            if(!stmt || !stmt->is_node_type(AST::NodeType::Port)) {
                continue;
            }
            const auto direction = AST::cast_to<AST::Port>(stmt)->get_direction();
            if(direction == AST::Port::DirectionEnum::NONE) {
                continue;
            }
            written.push_back(direction == AST::Port::DirectionEnum::OUTPUT ||
                              direction == AST::Port::DirectionEnum::INOUT ||
                              direction == AST::Port::DirectionEnum::REF);
        }
    }
    return written;
}

/// Collect in @p out the variables declared in the module or in its
/// generate blocks: those outside any procedural construct.
void collect_static_vars(const AST::Node::Ptr &node, std::set<std::string> &out)
{
    if(!node || node->is_node_type(AST::NodeType::Initial) ||
       node->is_node_category(AST::NodeType::Always) ||
       node->is_node_type(AST::NodeType::Function) || node->is_node_type(AST::NodeType::Task)) {
        return;
    }
    if(node->is_node_category(AST::NodeType::Var)) {
        out.insert(AST::cast_to<AST::Var>(node)->get_name());
        return;
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        collect_static_vars(child, out);
    }
}

/// Collect in @p out the names @p node reads, but those of @p stepping
/// inside a loop that steps them: the loop owns those reads. The whole
/// target of an assignment is a write, not a read.
void collect_reads_after_loops(const AST::Node::Ptr &node, const std::set<std::string> &stepping,
                               std::set<std::string> &out, bool skip_contexts = false)
{
    if(!node || (skip_contexts && is_context(node))) {
        return;
    }
    if(node->is_node_type(AST::NodeType::ForStatement)) {
        const auto loop = AST::cast_to<AST::ForStatement>(node);
        const std::string name = stepped_name(loop);
        // A loop that steps again the index of an enclosing loop leaves its
        // value to that loop's condition and step.
        if(!name.empty() && stepping.count(name)) {
            out.insert(name);
        }
        if(!name.empty() && !stepping.count(name)) {
            // The init reads the value an earlier loop left, before this
            // one steps the index.
            collect_reads_after_loops(loop->get_pre()->get_right(), stepping, out, skip_contexts);
            std::set<std::string> inner = stepping;
            inner.insert(name);
            collect_reads_after_loops(loop->get_cond(), inner, out, skip_contexts);
            collect_reads_after_loops(loop->get_post(), inner, out, skip_contexts);
            collect_reads_after_loops(loop->get_statement(), inner, out, skip_contexts);
            return;
        }
    }
    if(node->is_node_type(AST::NodeType::Lvalue)) {
        const auto &var = AST::cast_to<AST::Lvalue>(node)->get_var();
        if(var && var->is_node_category(AST::NodeType::Identifier)) {
            return;
        }
    }
    if(node->is_node_category(AST::NodeType::Identifier)) {
        // A name that carries a hierarchical path or a scope reads another
        // variable.
        const auto id = AST::cast_to<AST::Identifier>(node);
        if(!id->get_hier() && !id->get_scope() && !stepping.count(id->get_name())) {
            out.insert(id->get_name());
        }
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        collect_reads_after_loops(child, stepping, out, skip_contexts);
    }
}

/// The for loops of @p node, outer ones first, in the order of the text.
void collect_for_loops(const AST::Node::Ptr &node, std::vector<AST::ForStatement::Ptr> &out)
{
    if(!node) {
        return;
    }
    if(node->is_node_type(AST::NodeType::ForStatement)) {
        out.push_back(AST::cast_to<AST::ForStatement>(node));
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        collect_for_loops(child, out);
    }
}

/// Collect in @p out the labels of the blocks of @p node.
void collect_block_labels(const AST::Node::Ptr &node, std::set<std::string> &out)
{
    if(!node) {
        return;
    }
    if(node->is_node_type(AST::NodeType::Block)) {
        const std::string &label = AST::cast_to<AST::Block>(node)->get_scope();
        if(!label.empty()) {
            out.insert(label);
        }
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        collect_block_labels(child, out);
    }
}

/// Collect in @p out the variables @p node names by a path through one of
/// the blocks @p labels (`copy[0].m`, `blk.t`): a path through a variable
/// or an instance names a member of it, another variable.
void collect_path_reads(const AST::Node::Ptr &node, const std::set<std::string> &labels,
                        std::set<std::string> &out)
{
    if(!node) {
        return;
    }
    if(node->is_node_category(AST::NodeType::Identifier)) {
        const auto id = AST::cast_to<AST::Identifier>(node);
        const auto path = id->get_hier() ? id->get_hier()->get_labellist() : nullptr;
        if(path && !path->empty() && path->front() && labels.count(path->front()->get_name())) {
            out.insert(id->get_name());
        }
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        collect_path_reads(child, labels, out);
    }
}

/// Whether @p node declares a variable named @p name: in a block, or in
/// the header of a loop.
bool declares(const AST::Node::Ptr &node, const std::string &name)
{
    if(!node) {
        return false;
    }
    if(node->is_node_category(AST::NodeType::Var) &&
       AST::cast_to<AST::Var>(node)->get_name() == name) {
        return true;
    }
    if(node->is_node_type(AST::NodeType::ForStatement)) {
        const auto loop = AST::cast_to<AST::ForStatement>(node);
        if(loop->get_var_decl() != AST::ForStatement::Var_declEnum::NONE &&
           stepped_name(loop) == name) {
            return true;
        }
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        if(declares(child, name)) {
            return true;
        }
    }
    return false;
}

/// Whether @p node declares a variable @p name with a static lifetime.
bool declares_static(const AST::Node::Ptr &node, const std::string &name)
{
    if(!node) {
        return false;
    }
    if(node->is_node_category(AST::NodeType::Var)) {
        const auto var = AST::cast_to<AST::Var>(node);
        if(var->get_name() == name && var->get_lifetime() == AST::Var::LifetimeEnum::STATIC) {
            return true;
        }
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        if(declares_static(child, name)) {
            return true;
        }
    }
    return false;
}

/// Whether each activation of @p subroutine has its own variable @p name.
bool has_own_copy(const AST::Node::Ptr &subroutine, const std::string &name)
{
    const bool automatic = subroutine->is_node_type(AST::NodeType::Function)
                               ? AST::cast_to<AST::Function>(subroutine)->get_lifetime() ==
                                     AST::Function::LifetimeEnum::AUTOMATIC
                               : AST::cast_to<AST::Task>(subroutine)->get_lifetime() ==
                                     AST::Task::LifetimeEnum::AUTOMATIC;
    return automatic && declares(subroutine, name) && !declares_static(subroutine, name);
}

/// The processes and subroutines of @p node.
void collect_contexts(const AST::Node::Ptr &node, std::vector<AST::Node::Ptr> &out)
{
    if(!node) {
        return;
    }
    if(is_context(node)) {
        out.push_back(node);
        return;
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        collect_contexts(child, out);
    }
}

/// What a run through a statement does first with a variable.
enum class FirstUse
{
    NONE,
    WRITTEN,   ///< written whole on every path
    MAYBE_READ ///< read, or left as it is on some path
};

FirstUse first_use(const AST::Node::ListPtr &stmts, const std::string &name);

FirstUse first_use_of_branches(const std::vector<AST::Node::Ptr> &branches, bool complete,
                               const std::string &name);

FirstUse first_use(const AST::Node::Ptr &stmt, const std::string &name)
{
    if(!mentions(stmt, name)) {
        return FirstUse::NONE;
    }
    if(stmt->is_node_type(AST::NodeType::Block)) {
        return first_use(AST::cast_to<AST::Block>(stmt)->get_statements(), name);
    }
    if(stmt->is_node_type(AST::NodeType::BlockingSubstitution)) {
        const auto &assign = AST::cast_to<AST::BlockingSubstitution>(stmt);
        const AST::Node::Ptr target = assign->get_left() ? assign->get_left()->get_var() : nullptr;
        const bool whole = target && target->is_node_type(AST::NodeType::Identifier) &&
                           !AST::cast_to<AST::Identifier>(target)->get_hier() &&
                           !mentions(AST::to_node(assign->get_right()), name);
        return whole ? FirstUse::WRITTEN : FirstUse::MAYBE_READ;
    }
    if(stmt->is_node_type(AST::NodeType::IfStatement)) {
        const auto &branch = AST::cast_to<AST::IfStatement>(stmt);
        if(mentions(branch->get_cond(), name)) {
            return FirstUse::MAYBE_READ;
        }
        return first_use_of_branches({branch->get_true_statement(), branch->get_false_statement()},
                                     true, name);
    }
    if(stmt->is_node_category(AST::NodeType::CaseStatement)) {
        const auto &cases = AST::cast_to<AST::CaseStatement>(stmt);
        bool has_default = false;
        std::vector<AST::Node::Ptr> branches;
        if(mentions(cases->get_comp(), name) || !cases->get_caselist()) {
            return FirstUse::MAYBE_READ;
        }
        for(const AST::Case::Ptr &item : *cases->get_caselist()) {
            if(!item->get_cond()) {
                has_default = true;
            } else {
                for(const AST::Node::Ptr &cond : *item->get_cond()) {
                    if(mentions(cond, name)) {
                        return FirstUse::MAYBE_READ;
                    }
                }
            }
            branches.push_back(item->get_statement());
        }
        return first_use_of_branches(branches, has_default, name);
    }
    return FirstUse::MAYBE_READ;
}

FirstUse first_use(const AST::Node::ListPtr &stmts, const std::string &name)
{
    if(stmts) {
        for(const AST::Node::Ptr &stmt : *stmts) {
            const FirstUse use = first_use(stmt, name);
            if(use != FirstUse::NONE) {
                return use;
            }
        }
    }
    return FirstUse::NONE;
}

FirstUse first_use_of_branches(const std::vector<AST::Node::Ptr> &branches, bool complete,
                               const std::string &name)
{
    bool written = complete;
    for(const AST::Node::Ptr &branch : branches) {
        const FirstUse use = first_use(branch, name);
        if(use == FirstUse::MAYBE_READ) {
            return use;
        }
        written = written && use == FirstUse::WRITTEN;
    }
    return written ? FirstUse::WRITTEN : FirstUse::MAYBE_READ;
}

/// The alternative arms of a conditional generate construct: the branches of
/// an if, or the per-item statements of a case. Empty for any other node. Only
/// arms of ONE construct may share a block name (IEEE 1800-2017 §27.5).
std::set<const AST::Node *> conditional_arms(const AST::Node::Ptr &node)
{
    std::set<const AST::Node *> arms;
    if(node->is_node_type(AST::NodeType::IfStatement)) {
        const auto &ifs = AST::cast_to<AST::IfStatement>(node);
        if(ifs->get_true_statement()) {
            arms.insert(ifs->get_true_statement().get());
        }
        if(ifs->get_false_statement()) {
            arms.insert(ifs->get_false_statement().get());
        }
    } else if(node->is_node_category(AST::NodeType::CaseStatement)) {
        const auto &cases = AST::cast_to<AST::CaseStatement>(node)->get_caselist();
        if(cases) {
            for(const AST::Case::Ptr &c : *cases) {
                if(c) {
                    arms.insert(AST::to_node(c).get());
                }
            }
        }
    }
    return arms;
}

/// True when @p scope_str indexes a block that WAS unrolled — its
/// `name[` stem matches a mapped scope — yet this exact path was never
/// created. Such a reference (out-of-range index, misspelled sibling of a
/// real one) can never bind: the block no longer exists after unrolling.
bool names_unrolled_scope(const std::string &scope_str,
                          const std::map<std::string, std::string> &scope_map)
{
    const std::size_t bracket = scope_str.find('[');
    if(bracket == std::string::npos) {
        return false;
    }
    const std::string stem = scope_str.substr(0, bracket + 1);
    for(const auto &entry : scope_map) {
        if(entry.first.compare(0, stem.size(), stem) == 0) {
            return true;
        }
    }
    return false;
}
} // namespace

namespace
{

/// Whether an expression reads a variable or calls a function: its value may
/// then change from one iteration to the next.
bool reads_a_name(const AST::Node::Ptr &node)
{
    if(!node) {
        return false;
    }
    if(node->is_node_type(AST::NodeType::Identifier) ||
       node->is_node_category(AST::NodeType::Call)) {
        return true;
    }
    const AST::Node::ListPtr children = node->get_children();
    return std::any_of(children->begin(), children->end(), reads_a_name);
}

void collect_callers(const AST::Node::Ptr &node, std::set<std::string> &machines,
                     std::set<std::string> &others)
{
    if(!node || node->is_node_type(AST::NodeType::Task) ||
       node->is_node_type(AST::NodeType::Function)) {
        return;
    }
    if(Analysis::Module::is_fsm_mark(node)) {
        Analysis::Statement::collect_call_names(node, machines);
        return;
    }
    if(node->is_node_type(AST::NodeType::Initial) ||
       node->is_node_category(AST::NodeType::Always)) {
        Analysis::Statement::collect_call_names(node, others);
        return;
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        collect_callers(child, machines, others);
    }
}

/// The tasks that only the marked processes of @p module call, directly or
/// through another task: the lowering expands them in those processes.
std::set<std::string> tasks_of_the_machines(const AST::Node::Ptr &module)
{
    std::map<std::string, AST::Task::Ptr> tasks;
    const auto &task_nodes = Analysis::Module::get_task_nodes(module);
    if(task_nodes) {
        for(const auto &task : *task_nodes) {
            tasks[task->get_name()] = task;
        }
    }
    const auto reached = [&tasks](std::set<std::string> called) {
        std::set<std::string> found;
        while(!called.empty()) {
            const std::string name = *called.begin();
            called.erase(called.begin());
            const auto task = tasks.find(name);
            if(task != tasks.end() && found.insert(name).second) {
                Analysis::Statement::collect_call_names(AST::to_node(task->second), called);
            }
        }
        return found;
    };
    std::set<std::string> machines;
    std::set<std::string> others;
    collect_callers(module, machines, others);
    std::set<std::string> lowered = reached(machines);
    for(const std::string &name : reached(others)) {
        lowered.erase(name);
    }
    return lowered;
}

} // namespace

LoopUnrolling::LoopUnrolling(const FunctionMap &function_map) : m_function_map(function_map) {}

LoopUnrolling::LoopUnrolling(Analysis::UniqueDeclaration::IdentifierSet pre_declared)
{
    m_scope_declared = std::move(pre_declared);
}

int LoopUnrolling::check_no_unroll(const AST::Node::Ptr &node)
{
    if(!node) {
        return 0;
    }
    int ret = 0;
    if(has_no_unroll(node)) {
        const auto &statements = AST::cast_to<AST::Pragmalist>(node)->get_statements();
        const bool on_loop =
            statements && !statements->empty() &&
            std::all_of(statements->begin(), statements->end(), [](const AST::Node::Ptr &stmt) {
                return stmt && (stmt->is_node_type(AST::NodeType::ForStatement) ||
                                stmt->is_node_type(AST::NodeType::RepeatStatement) ||
                                stmt->is_node_type(AST::NodeType::WhileStatement) ||
                                stmt->is_node_type(AST::NodeType::DoWhileStatement) ||
                                stmt->is_node_type(AST::NodeType::ForeverStatement));
            });
        if(!on_loop) {
            LOG_ERROR_N(node) << "(* veriparse_no_unroll *) is not on a loop: write it "
                              << "directly before the loop to keep rolled";
            ret += 1;
        }
    }
    const auto &children = node->get_children();
    for(const auto &child : *children) {
        ret += check_no_unroll(child);
    }
    return ret;
}

int LoopUnrolling::run(AST::Node::Ptr node)
{
    m_types.clear();
    m_types.collect(node);
    if(m_module) {
        collect_module_facts(m_module);
    }
    return process(node, nullptr);
}

void LoopUnrolling::collect_module_facts(const AST::Node::Ptr &module)
{
    m_subroutines.clear();
    if(const auto &tasks = Analysis::Module::get_task_nodes(module)) {
        for(const auto &task : *tasks) {
            m_subroutines[task->get_name()] = AST::to_node(task);
        }
    }
    if(const auto &functions = Analysis::Module::get_function_nodes(module)) {
        for(const auto &function : *functions) {
            m_subroutines[function->get_name()] = AST::to_node(function);
        }
    }
    std::set<std::string> static_vars;
    collect_static_vars(module, static_vars);

    // The names each process and subroutine reads after its loops, and
    // those the code outside them reads.
    std::vector<AST::Node::Ptr> contexts;
    collect_contexts(module, contexts);
    std::vector<std::set<std::string>> context_reads;
    std::set<std::string> read;
    for(const AST::Node::Ptr &context : contexts) {
        std::set<std::string> reads;
        collect_reads_after_loops(context, {}, reads);
        read.insert(reads.begin(), reads.end());
        context_reads.push_back(std::move(reads));
    }
    std::set<std::string> outside_reads;
    collect_reads_after_loops(module, {}, outside_reads, true);
    read.insert(outside_reads.begin(), outside_reads.end());

    // What reads an index from outside the code that steps it: the code
    // outside the processes, a process or a subroutine with no loop on
    // it, the outside of the module through an output port, and a path
    // through a block.
    std::set<std::string> external = outside_reads;
    for(std::size_t c = 0; c < contexts.size(); ++c) {
        std::vector<AST::ForStatement::Ptr> loops;
        collect_for_loops(contexts[c], loops);
        std::set<std::string> stepped;
        for(const auto &loop : loops) {
            stepped.insert(stepped_name(loop));
        }
        for(const auto &name : context_reads[c]) {
            if(!stepped.count(name)) {
                external.insert(name);
            }
        }
    }
    if(module->is_node_type(AST::NodeType::Module)) {
        for(const auto &name : Analysis::Module::get_output_names(module)) {
            external.insert(name);
        }
        for(const auto &name : Analysis::Module::get_inout_names(module)) {
            external.insert(name);
        }
    }
    std::set<std::string> labels;
    collect_block_labels(module, labels);
    collect_path_reads(module, labels, external);
    // The facts of each loop, found on the loop as written: the copies the
    // unrolling makes take them along, whatever names they are given.
    m_loop_facts.clear();
    for(std::size_t c = 0; c < contexts.size(); ++c) {
        const auto &reads = context_reads[c];
        std::vector<AST::ForStatement::Ptr> loops;
        collect_for_loops(contexts[c], loops);
        for(const auto &loop : loops) {
            const std::string name = stepped_name(loop);
            if(name.empty()) {
                continue;
            }
            LoopFacts facts = loop_facts_of(loop, name);
            // Read in the loop's own code after it, or from outside the
            // code that steps it (IEEE 1800-2017 §12.7.1): another process
            // that loops on the index reads its own value. A subroutine
            // runs in the process that calls it: the caller may read what
            // it left.
            const bool subroutine = contexts[c]->is_node_type(AST::NodeType::Function) ||
                                    contexts[c]->is_node_type(AST::NodeType::Task);
            facts.read_after =
                reads.count(name) || external.count(name) || (subroutine && read.count(name));
            facts.static_index = static_vars.count(name) != 0;
            m_loop_facts[AST::to_node(loop)] = facts;
        }
    }
}

LoopUnrolling::LoopFacts LoopUnrolling::loop_facts_of(const AST::ForStatement::Ptr &loop,
                                                      const std::string &name) const
{
    LoopFacts facts;
    facts.declared_inside = declares(loop->get_statement(), name);
    std::set<std::string> visited;
    bool deferred = false;
    if(assigns(loop->get_statement(), name, visited, deferred, facts.undeclared)) {
        facts.assigned = deferred ? LoopFacts::Assigned::DEFERRED : LoopFacts::Assigned::YES;
    }
    return facts;
}

LoopUnrolling::LoopFacts LoopUnrolling::loop_facts(const AST::ForStatement::Ptr &loop) const
{
    const auto found = m_loop_facts.find(AST::to_node(loop));
    if(found != m_loop_facts.end()) {
        return found->second;
    }
    // A loop outside every process, or unrolled with no module around it:
    // only its own body is known.
    return loop_facts_of(loop, stepped_name(loop));
}

void LoopUnrolling::copy_loop_facts(const AST::Node::ListPtr &from, const AST::Node::ListPtr &to)
{
    std::vector<AST::ForStatement::Ptr> originals;
    std::vector<AST::ForStatement::Ptr> copies;
    for(const auto &node : *from) {
        collect_for_loops(node, originals);
    }
    for(const auto &node : *to) {
        collect_for_loops(node, copies);
    }
    for(std::size_t i = 0; i < originals.size() && i < copies.size(); ++i) {
        const auto found = m_loop_facts.find(AST::to_node(originals[i]));
        if(found != m_loop_facts.end()) {
            m_loop_facts[AST::to_node(copies[i])] = found->second;
        }
    }
}

int LoopUnrolling::process(AST::Node::Ptr node, AST::Node::Ptr parent)
{
    int ret;

    m_scope_map.clear();
    m_scope_names.clear();
    m_plain_scopes.clear();
    m_blocks.clear();
    m_arm_construct.clear();
    m_arm_around.clear();
    m_path_labels.clear();

    ret = check_no_unroll(node);
    if(ret) {
        return ret;
    }

    ret = Analysis::UniqueDeclaration::analyze(node, m_scope_declared);
    if(ret) {
        return ret;
    }

    ret = unroll(node, parent, "");
    if(ret) {
        return ret;
    }

    ret = rename_scoped_identifiers(node, parent);
    if(ret) {
        return ret;
    }

    return 0;
}

int LoopUnrolling::analyze_loop_jumps(const AST::Node::Ptr &body, const AST::Node::Ptr &loop,
                                      bool &lower_break_after, AST::Node::Ptr &new_body)
{
    lower_break_after = false;
    new_body = nullptr;

    const bool has_break = owns_jump_of(body, AST::NodeType::Break);
    const bool has_continue = owns_jump_of(body, AST::NodeType::Continue);
    if(!has_break && !has_continue) {
        return 0;
    }

    const AST::Node::ListPtr body_stmts = body_statement_list(body);

    bool ok = !(has_break && has_continue); // mixed break+continue: not handled
    if(ok && has_continue) {
        // `continue` is lowered into the body now: each iteration guards its own
        // remainder, so the lowered body replaces the original.
        const auto &lowered = lower_jump_seq(body_stmts, AST::NodeType::Continue, ok);
        if(ok) {
            const std::string body_scope = body->is_node_type(AST::NodeType::Block)
                                               ? AST::cast_to<AST::Block>(body)->get_scope()
                                               : std::string();
            new_body = std::make_shared<AST::Block>(lowered, body_scope);
        }
    } else if(ok) {
        // `break` is lowered across the flat unrolled list afterwards; only the
        // shape is validated here.
        ok = can_lower_jump_seq(body_stmts, AST::NodeType::Break);
    }
    if(!ok) {
        LOG_WARNING_N(loop) << "loop uses break/continue in a form that cannot be unrolled; "
                               "leaving it intact";
        return 1;
    }

    lower_break_after = has_break;
    return 0;
}

std::string LoopUnrolling::loop_scope(const AST::Node::Ptr &body, const AST::Node::Ptr &loop)
{
    std::string scope;
    if(body->is_node_type(AST::NodeType::Block)) {
        scope = AST::cast_to<AST::Block>(body)->get_scope();
        LOG_TRACE_N(loop) << "loop scope: " << scope;
    }
    if(scope.empty()) {
        // An unnamed loop body is the normal case (a named block is only
        // needed for hierarchical references into the loop); a generated
        // unique scope serves the renaming.
        LOG_DEBUG_N(loop) << "unnamed loop body, generating a unique scope";
        scope = Analysis::UniqueDeclaration::get_unique_identifier(scope, m_scope_declared);
    }
    return scope;
}

void LoopUnrolling::complete_paths(const AST::Node::ListPtr &stmts, const std::string &path) const
{
    using Labels = std::set<std::string>;
    // The labels of the scope that holds @p node: a block without a name, a
    // conditional and a process are part of it.
    const std::function<void(const AST::Node::Ptr &, Labels &)> collect =
        [&collect](const AST::Node::Ptr &node, Labels &labels) {
            if(!node) {
                return;
            }
            if(node->is_node_type(AST::NodeType::Block) &&
               !AST::cast_to<AST::Block>(node)->get_scope().empty()) {
                labels.insert(AST::cast_to<AST::Block>(node)->get_scope());
                return;
            }
            if(node->is_node_type(AST::NodeType::Function) ||
               node->is_node_type(AST::NodeType::Task)) {
                return;
            }
            const AST::Node::ListPtr children = node->get_children();
            for(const AST::Node::Ptr &child : *children) {
                collect(child, labels);
            }
        };
    // The named scopes around the node visited, from the copy itself.
    struct Scope
    {
        std::string label;
        Labels labels;
        /// Under a loop of the copy, which completes its own paths, or in a
        /// subroutine, where the blocks have no path of the copy.
        bool elsewhere;
    };
    std::vector<Scope> scopes(1);
    scopes.front().elsewhere = false;
    for(const AST::Node::Ptr &stmt : *stmts) {
        collect(stmt, scopes.front().labels);
    }
    const std::vector<std::string> &around = m_path_labels.at(path);
    const auto push_front = [](const AST::Identifier::Ptr &id, const std::string &name) {
        auto label = std::make_shared<AST::HierLabel>(id->get_filename(), id->get_line());
        label->set_name(name);
        id->get_hier()->get_labellist()->push_front(label);
    };
    const auto complete = [&](const AST::Identifier::Ptr &id) {
        const auto labels = id->get_hier() ? id->get_hier()->get_labellist() : nullptr;
        if(!labels || labels->empty()) {
            return;
        }
        const std::string first = labels->front()->get_name();
        const auto holder =
            std::find_if(scopes.rbegin(), scopes.rend(),
                         [&first](const Scope &scope) { return scope.labels.count(first) != 0; });
        if(holder == scopes.rend() || holder->elsewhere) {
            return;
        }
        for(auto scope = holder; std::next(scope) != scopes.rend(); ++scope) {
            push_front(id, scope->label);
        }
        for(auto label = around.rbegin(); label != around.rend(); ++label) {
            push_front(id, *label);
        }
    };
    const std::function<void(const AST::Node::Ptr &, bool)> visit = [&](const AST::Node::Ptr &node,
                                                                        bool elsewhere) {
        if(!node) {
            return;
        }
        if(node->is_node_type(AST::NodeType::Identifier)) {
            complete(AST::cast_to<AST::Identifier>(node));
        }
        // Nor is the path into a subroutine one through the blocks.
        elsewhere = elsewhere || node->is_node_type(AST::NodeType::ForStatement) ||
                    node->is_node_type(AST::NodeType::RepeatStatement) ||
                    node->is_node_type(AST::NodeType::Function) ||
                    node->is_node_type(AST::NodeType::Task);
        std::string label;
        if(node->is_node_type(AST::NodeType::Block)) {
            label = AST::cast_to<AST::Block>(node)->get_scope();
        } else if(node->is_node_type(AST::NodeType::Function)) {
            label = AST::cast_to<AST::Function>(node)->get_name();
        } else if(node->is_node_type(AST::NodeType::Task)) {
            label = AST::cast_to<AST::Task>(node)->get_name();
        }
        const AST::Node::ListPtr children = node->get_children();
        if(!label.empty()) {
            scopes.push_back({label, {}, elsewhere});
            for(const AST::Node::Ptr &child : *children) {
                collect(child, scopes.back().labels);
            }
        }
        for(const AST::Node::Ptr &child : *children) {
            visit(child, elsewhere);
        }
        if(!label.empty()) {
            scopes.pop_back();
        }
    };
    for(const AST::Node::Ptr &stmt : *stmts) {
        visit(stmt, false);
    }
}

void LoopUnrolling::rename_labels(const AST::Node::ListPtr &stmts, const std::string &suffix)
{
    std::map<std::string, std::string> labels;
    // The blocks of a generate loop have their labels until BranchSelection
    // gives them to the declarations (ADR-0018): those of a process stay.
    bool procedural = m_procedural;
    const std::function<void(const AST::Node::Ptr &)> declare = [&](const AST::Node::Ptr &node) {
        if(!node || Analysis::Module::is_fsm_mark(node) ||
           node->is_node_type(AST::NodeType::Function) || node->is_node_type(AST::NodeType::Task)) {
            return;
        }
        const bool around = procedural;
        procedural = procedural || is_process(node);
        if(procedural && node->is_node_type(AST::NodeType::Block)) {
            const auto &block = AST::cast_to<AST::Block>(node);
            if(!block->get_scope().empty()) {
                // The alternatives of a conditional keep one label.
                std::string &label = labels[block->get_scope()];
                if(label.empty()) {
                    label = Analysis::UniqueDeclaration::get_numbered_identifier(
                        block->get_scope() + "_" + suffix, m_scope_declared);
                }
                block->set_scope(label);
            }
        }
        const AST::Node::ListPtr children = node->get_children();
        for(const AST::Node::Ptr &child : *children) {
            declare(child);
        }
        procedural = around;
    };
    const std::function<void(const AST::Node::Ptr &)> refer = [&](const AST::Node::Ptr &node) {
        if(!node) {
            return;
        }
        if(node->is_node_type(AST::NodeType::Disable)) {
            const AST::Node::Ptr dest = AST::cast_to<AST::Disable>(node)->get_dest();
            if(dest && dest->is_node_type(AST::NodeType::Identifier)) {
                const auto &id = AST::cast_to<AST::Identifier>(dest);
                const auto found = labels.find(id->get_name());
                if(found != labels.end()) {
                    id->set_name(found->second);
                }
            }
        }
        const AST::Node::ListPtr children = node->get_children();
        for(const AST::Node::Ptr &child : *children) {
            refer(child);
        }
    };
    for(const AST::Node::Ptr &stmt : *stmts) {
        declare(stmt);
    }
    if(!labels.empty()) {
        for(const AST::Node::Ptr &stmt : *stmts) {
            refer(stmt);
        }
    }
}

int LoopUnrolling::check_initial_values(const AST::Node::Ptr &node, bool in_body) const
{
    if(!node) {
        return 0;
    }
    if(node->is_node_type(AST::NodeType::Var)) {
        const auto &var = AST::cast_to<AST::Var>(node);
        const bool is_static = var->get_lifetime() == AST::Var::LifetimeEnum::STATIC;
        if(!var->get_init() || var->get_lifetime() == AST::Var::LifetimeEnum::AUTOMATIC ||
           (is_static ? in_body : m_automatic || m_entry_values)) {
            return 0;
        }
        // One constant or one per iteration is the same.
        if(var->get_is_const() && !reads_a_name(AST::to_node(var->get_init()->get_var()))) {
            return 0;
        }
        if(is_static) {
            LOG_ERROR_N(node) << "static variable '" << var->get_name() << "' has an initial value "
                              << "in a block inside the body of a loop: the iterations share it, "
                              << "which unrolling the loop cannot keep — declare it before the "
                              << "loop";
        } else {
            LOG_ERROR_N(node) << "variable '" << var->get_name() << "', declared in the body of a "
                              << "loop, has an initial value and no lifetime: one value for each "
                              << "iteration, or one for all — write 'automatic' or 'static' (IEEE "
                              << "1800-2017 §6.21)";
        }
        return 1;
    }
    int ret = 0;
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        ret |= check_initial_values(child, false);
    }
    return ret;
}

int LoopUnrolling::kept_variables(const AST::Node::ListPtr &stmts, bool runs,
                                  std::set<std::string> &kept) const
{
    if(!m_procedural) {
        return 0;
    }
    int ret = 0;
    for(const AST::Node::Ptr &stmt : *stmts) {
        if(runs) {
            ret |= check_initial_values(stmt, true);
        }
        if(!stmt || !stmt->is_node_type(AST::NodeType::Var)) {
            continue;
        }
        const auto &var = AST::cast_to<AST::Var>(stmt);
        const bool is_static = var->get_lifetime() == AST::Var::LifetimeEnum::STATIC;
        const bool is_automatic =
            var->get_lifetime() == AST::Var::LifetimeEnum::AUTOMATIC || (!is_static && m_automatic);
        if(var->get_init()
               ? is_static
               : !is_automatic && first_use(stmts, var->get_name()) == FirstUse::MAYBE_READ) {
            kept.insert(var->get_name());
        }
    }
    return ret;
}

void LoopUnrolling::name_iteration(const AST::Node::ListPtr &stmts, const std::string &suffix,
                                   const std::string &path, const std::set<std::string> &kept,
                                   bool first)
{
    auto &names = m_scope_names[path];
    AnnotateDeclaration annotate("^.*$", "$&_" + suffix, true);
    annotate.set_name_adjuster([this, &names, &kept](const std::string &name,
                                                     const std::string &renamed) {
        if(kept.count(name)) {
            return name;
        }
        // The other alternative of a generate conditional may have used
        // the path: a reference reads the one that is selected.
        const auto known = names.find(name);
        if(known != names.end()) {
            return known->second;
        }
        return names
            .emplace(name, Analysis::UniqueDeclaration::get_numbered_identifier(renamed,
                                                                                m_scope_declared))
            .first->second;
    });
    // We put the stmts vector in a AST::Block in order to
    // annotate all stmts at a time.
    annotate.run(std::make_shared<AST::Block>(stmts, ""));

    if(!first) {
        stmts->remove_if([&kept](const AST::Node::Ptr &stmt) {
            return stmt && stmt->is_node_type(AST::NodeType::Var) &&
                   kept.count(AST::cast_to<AST::Var>(stmt)->get_name());
        });
    }
}

int LoopUnrolling::unroll_iteration(const AST::Node::Ptr &loop, const AST::Node::ListPtr &stmts,
                                    const std::string &src_scope, const std::string &scope_state,
                                    const std::string &dest_scope,
                                    const AST::Node::ListPtr &unrolled_stmts, const AST::Node *arm,
                                    bool first)
{
    const std::string new_scope_state = scope_state + src_scope + ".";
    if(map_scope(new_scope_state, scope_state, dest_scope, arm)) {
        LOG_ERROR_N(loop) << "error during scope mapping";
        return 1;
    }

    complete_paths(stmts, new_scope_state);

    // The block holds the recursion results: a nested unroll replaces its inner
    // list, so the block — not the pre-recursion @p stmts pointer — is what gets
    // spliced.
    const auto &block_tmp = std::make_shared<AST::Block>(stmts, src_scope);
    auto recurse_fct = [this, &new_scope_state, arm](AST::Node::Ptr n, AST::Node::Ptr p) {
        return unroll(n, p, new_scope_state, arm);
    };
    if(recurse(block_tmp, stmts, recurse_fct)) {
        return 1;
    }

    // A body whose nested loops all unrolled to nothing has no statement
    // left.
    const AST::Node::ListPtr unrolled = block_tmp->get_statements();
    if(!unrolled) {
        return 0;
    }
    if(!first && !m_fsm_process) {
        rename_labels(unrolled, dest_scope);
    }
    unrolled_stmts->splice(unrolled_stmts->end(), *unrolled);
    return 0;
}

int LoopUnrolling::install_unrolled(const AST::Node::Ptr &parent, const AST::Node::Ptr &loop,
                                    AST::Node::ListPtr unrolled_stmts, bool lower_break_after)
{
    // Lower `break` across the whole unrolled sequence: it skips the rest of its
    // own iteration and every later one (ADR-0005 §3.2).
    if(lower_break_after) {
        bool ok = true;
        unrolled_stmts = lower_jump_seq(unrolled_stmts, AST::NodeType::Break, ok);
        if(!ok) {
            // A truncated sequence must not be installed; analyze_loop_jumps
            // validated the body shape, so this is an internal inconsistency.
            LOG_ERROR_N(loop) << "break lowering failed on the unrolled sequence";
            return 1;
        }
    }

    pickup_statements(parent, loop, unrolled_stmts);
    return 0;
}

int LoopUnrolling::unroll(AST::Node::Ptr node, AST::Node::Ptr parent, const std::string scope_state,
                          const AST::Node *arm)
{
    if(!node) {
        return 0;
    }

    if(node->is_node_type(AST::NodeType::ForStatement) && !has_no_unroll(parent)) {
        const AST::ForStatement::Ptr for_node = AST::cast_to<AST::ForStatement>(node);

        if(!parent) {
            LOG_ERROR_N(for_node) << "could not unroll loop, no parent";
            return 1;
        }

        // A loop whose body was a null statement, or an empty block an
        // earlier pass dissolved, unrolls like one over an empty block.
        if(!for_node->get_statement()) {
            for_node->set_statement(
                std::make_shared<AST::Block>(std::make_shared<AST::Node::List>(), "",
                                             for_node->get_filename(), for_node->get_line()));
        }

        // Jump lowering (ADR-0005 §3.2): a break/continue cannot simply be cloned —
        // it would land outside any loop.
        bool lower_break_after = false;
        AST::Node::Ptr new_body;
        if(analyze_loop_jumps(for_node->get_statement(), for_node, lower_break_after, new_body) !=
           0) {
            return 0; // left intact
        }
        if(new_body) {
            for_node->set_statement(new_body);
        }

        const std::string scope = loop_scope(for_node->get_statement(), for_node);

        // Look for the current for loop range
        AST::Node::Ptr exit_value;
        LoopUnrolling::RangePtr for_range = LoopUnrolling::get_for_range(for_node, &exit_value);
        if(for_range) {
            LOG_TRACE_N(for_node) << print_for_range(*for_range);

            const AST::Node::ListPtr stmts = body_statement_list(for_node->get_statement());

            // Replace the loop identifier in unrolled statements and annotate declarations
            AST::Node::ListPtr unrolled_stmts = std::make_shared<AST::Node::List>();
            std::set<std::string> kept;
            if(kept_variables(stmts, !for_range->second.empty(), kept)) {
                return 1;
            }
            bool first = true;

            // An index declared outside the loop holds, after it, the value
            // the loop left: the one of the iteration a break leaves, or
            // the first that fails the condition (IEEE 1800-2017 §12.7.1).
            // Where something reads it there, the copies carry the loop's
            // own init and steps, each before its iteration and the last
            // after them, so that a break skips those that follow it. In a
            // machine the index of the module is the loop's register, its
            // writes induced commits, as in a rolled loop (ADR-0014 §7.2).
            const LoopFacts facts = loop_facts(for_node);
            const bool keeps_value =
                m_procedural && for_node->get_var_decl() == AST::ForStatement::Var_declEnum::NONE &&
                exit_value && stepped_name(for_node) == for_range->first && facts.read_after;
            // The lowering takes a conditional value only in a register,
            // and a break makes the writes of the index conditional.
            if(keeps_value && lower_break_after && m_fsm_lowering && m_entry_values &&
               !facts.static_index) {
                LOG_ERROR_N(for_node)
                    << "loop index '" << for_range->first << "' is read after a loop a break "
                    << "can leave, in a marked process: declare the index in the module, where "
                    << "it is the loop's register";
                return 1;
            }
            const auto index_write = [&](const AST::Node::Ptr &value) {
                const std::string &fn = for_node->get_filename();
                const int ln = for_node->get_line();
                const auto &target = for_node->get_pre()->get_left()->get_var();
                if(m_fsm_lowering && m_entry_values && facts.static_index) {
                    return FsmDetail::make_induced_marker(
                        FsmDetail::make_nba_to(target->clone(), value->clone(), fn, ln),
                        FsmDetail::k_exit_marker, fn, ln);
                }
                auto lvalue = std::make_shared<AST::Lvalue>(fn, ln);
                lvalue->set_var(target->clone());
                auto rvalue = std::make_shared<AST::Rvalue>(fn, ln);
                rvalue->set_var(value->clone());
                auto write = std::make_shared<AST::BlockingSubstitution>(fn, ln);
                write->set_left(lvalue);
                write->set_right(rvalue);
                return AST::to_node(write);
            };

            for(AST::Node::Ptr p : for_range->second) {
                if(keeps_value) {
                    unrolled_stmts->push_back(index_write(p));
                }
                auto stmts_copy = AST::Node::clone_list(stmts);
                copy_loop_facts(stmts, stmts_copy);

                ASTReplace::replace_identifier(stmts_copy, for_range->first, p);

                const std::string loop_value = loop_value_text(p);
                const std::string src_scope = scope + "[" + loop_value + "]";
                const std::string dest_scope = for_range->first + "_" + loop_value_name(p);

                name_iteration(stmts_copy, dest_scope, scope_state + src_scope + ".", kept, first);
                // The declarations of the body have a name of their own in
                // each iteration: a loop nested in it finds their type.
                m_types.collect(std::make_shared<AST::Block>(stmts_copy, ""));

                if(unroll_iteration(node, stmts_copy, src_scope, scope_state, dest_scope,
                                    unrolled_stmts, arm, first)) {
                    return 1;
                }
                first = false;
            }
            if(keeps_value) {
                unrolled_stmts->push_back(index_write(exit_value));
            }

            return install_unrolled(parent, node, unrolled_stmts, lower_break_after);
        }
    }

    else if(node->is_node_type(AST::NodeType::RepeatStatement) && !has_no_unroll(parent)) {
        const AST::RepeatStatement::Ptr repeat_node = AST::cast_to<AST::RepeatStatement>(node);

        if(!parent) {
            LOG_ERROR_N(repeat_node) << "could not unroll loop, no parent";
            return 1;
        }

        // A loop whose body was a null statement, or an empty block an
        // earlier pass dissolved, unrolls like one over an empty block.
        if(!repeat_node->get_statement()) {
            repeat_node->set_statement(
                std::make_shared<AST::Block>(std::make_shared<AST::Node::List>(), "",
                                             repeat_node->get_filename(), repeat_node->get_line()));
        }

        // Jump lowering, exactly as for the for-loop above (ADR-0005 §3.2).
        bool lower_break_after = false;
        AST::Node::Ptr new_body;
        if(analyze_loop_jumps(repeat_node->get_statement(), repeat_node, lower_break_after,
                              new_body) != 0) {
            return 0; // left intact
        }
        if(new_body) {
            repeat_node->set_statement(new_body);
        }

        const std::string scope = loop_scope(repeat_node->get_statement(), repeat_node);

        mpz_class times;
        const bool known =
            ExpressionEvaluation(m_function_map).evaluate_count(repeat_node->get_times(), times);
        const unsigned long cap = VariableFolding::max_unroll_iterations();
        if(known && times > mpz_class(cap)) {
            LOG_WARNING_N(node) << "loop exceeded the unroll limit of " << cap
                                << " iterations; leaving it intact";
        } else if(known) {
            // A count that is not positive runs the body no time (IEEE
            // 1800-2017 §12.7.2).
            const unsigned long count = times > 0 ? times.convert_to<unsigned long>() : 0;

            const AST::Node::ListPtr stmts = body_statement_list(repeat_node->get_statement());

            AST::Node::ListPtr unrolled_stmts = std::make_shared<AST::Node::List>();
            std::set<std::string> kept;
            if(kept_variables(stmts, count != 0, kept)) {
                return 1;
            }
            for(unsigned long x = 0; x < count; x++) {
                AST::Node::ListPtr stmts_copy = AST::Node::clone_list(stmts);
                copy_loop_facts(stmts, stmts_copy);

                const std::string loop_value = std::to_string(x);
                const std::string src_scope = scope + "[" + loop_value + "]";

                name_iteration(stmts_copy, loop_value, scope_state + src_scope + ".", kept, x == 0);
                m_types.collect(std::make_shared<AST::Block>(stmts_copy, ""));

                if(unroll_iteration(node, stmts_copy, src_scope, scope_state, loop_value,
                                    unrolled_stmts, arm, x == 0)) {
                    return 1;
                }
            }

            return install_unrolled(parent, node, unrolled_stmts, lower_break_after);
        } else {
            LOG_WARNING_N(node) << "non integer repeat";
        }
    }

    switch(node->get_node_type()) {
    case AST::NodeType::Module: {
        m_automatic =
            AST::cast_to<AST::Module>(node)->get_lifetime() == AST::Module::LifetimeEnum::AUTOMATIC;
        m_lowered_tasks = tasks_of_the_machines(node);
        collect_module_facts(node);
        break;
    }
    case AST::NodeType::Initial:
    case AST::NodeType::Always:
    case AST::NodeType::AlwaysFF:
    case AST::NodeType::AlwaysComb:
    case AST::NodeType::AlwaysLatch:
    case AST::NodeType::Function:
    case AST::NodeType::Task: {
        const bool procedural = m_procedural;
        const bool automatic = m_automatic;
        m_procedural = true;
        m_fsm_process = parent ? Analysis::Module::is_fsm_mark(parent)
                               : node->is_node_type(AST::NodeType::Initial);
        m_entry_values =
            m_fsm_process || (node->is_node_type(AST::NodeType::Task) &&
                              m_lowered_tasks.count(AST::cast_to<AST::Task>(node)->get_name()));
        if(node->is_node_type(AST::NodeType::Function)) {
            m_automatic = AST::cast_to<AST::Function>(node)->get_lifetime() ==
                          AST::Function::LifetimeEnum::AUTOMATIC;
        } else if(node->is_node_type(AST::NodeType::Task)) {
            m_automatic =
                AST::cast_to<AST::Task>(node)->get_lifetime() == AST::Task::LifetimeEnum::AUTOMATIC;
        }
        // The blocks of a subroutine are not those of the module: a path
        // written in the module does not reach them.
        std::string inner_state = scope_state;
        if(node->is_node_type(AST::NodeType::Function) || node->is_node_type(AST::NodeType::Task)) {
            inner_state += (node->is_node_type(AST::NodeType::Function)
                                ? AST::cast_to<AST::Function>(node)->get_name()
                                : AST::cast_to<AST::Task>(node)->get_name()) +
                           ".";
            if(map_scope(inner_state, scope_state, "", arm)) {
                LOG_ERROR_N(node) << "error during scope mapping";
                return 1;
            }
            if(scope_state.empty() || m_plain_scopes.count(scope_state)) {
                m_plain_scopes.insert(inner_state);
            }
            m_path_labels[inner_state].clear();
        }
        const int ret = recurse_in_childs(node, [&](AST::Node::Ptr n, AST::Node::Ptr p) {
            return unroll(n, p, inner_state, arm);
        });
        m_procedural = procedural;
        m_automatic = automatic;
        m_fsm_process = false;
        m_entry_values = false;
        return ret;
    }
    default:
        break;
    }

    std::string new_scope_state = scope_state;
    // An unnamed generate block adds nothing to the paths written in it, and
    // its blocks have labels of their own in the module (ADR-0030 §3).
    if(node->is_node_type(AST::NodeType::Block) &&
       (m_procedural || !AST::cast_to<AST::Block>(node)->get_scope().empty())) {
        const auto &block = AST::cast_to<AST::Block>(node);

        std::string scope = block->get_scope();
        if(scope.empty()) {
            scope = Analysis::UniqueDeclaration::get_unique_identifier(scope, m_scope_declared);
        }

        new_scope_state.append(scope + ".");
        if(map_scope(new_scope_state, scope_state, "", arm)) {
            LOG_ERROR_N(node) << "error during scope mapping";
            return 1;
        }
        if(scope_state.empty() || m_plain_scopes.count(scope_state)) {
            m_plain_scopes.insert(new_scope_state);
        }
        m_blocks[new_scope_state] = block;
    }

    // Descending into a conditional: its branches are the ARMS of one
    // construct (§27.5) and may share their block names. Register each arm
    // with its construct so map_scope can tell a sibling-arm re-claim from a
    // real collision; the condition operands are not arms.
    const std::set<const AST::Node *> arms = conditional_arms(node);
    if(!arms.empty()) {
        for(const AST::Node *a : arms) {
            m_arm_construct[a] = node.get();
            m_arm_around[a] = arm;
        }
        const AST::Node::ListPtr children = node->get_children();
        int ret = 0;
        for(const AST::Node::Ptr &child : *children) {
            const AST::Node *child_arm = (child && arms.count(child.get())) ? child.get() : arm;
            ret += unroll(child, node, new_scope_state, child_arm);
        }
        return ret;
    }

    auto recurse_fct = [this, &new_scope_state, arm](AST::Node::Ptr n, AST::Node::Ptr p) {
        return unroll(n, p, new_scope_state, arm);
    };
    return recurse_in_childs(node, recurse_fct);
}

bool LoopUnrolling::are_alternatives(const AST::Node *left, const AST::Node *right) const
{
    const auto around = [this](const AST::Node *arm) {
        const auto found = m_arm_around.find(arm);
        return found == m_arm_around.end() ? nullptr : found->second;
    };
    for(const AST::Node *a = left; a; a = around(a)) {
        for(const AST::Node *b = right; b; b = around(b)) {
            if(a != b && m_arm_construct.at(a) == m_arm_construct.at(b)) {
                return true;
            }
        }
    }
    return false;
}

int LoopUnrolling::map_scope(const std::string &verilog_scope, const std::string &scope_state,
                             const std::string &rename_suffix, const AST::Node *arm)
{
    // Find scope mapping of the current state.
    std::string rename_suffix_prev;
    if(!scope_state.empty()) {
        auto itfind = m_scope_map.find(scope_state);
        if(itfind != m_scope_map.end()) {
            rename_suffix_prev = itfind->second;
        } else {
            LOG_ERROR << "scope " << scope_state << " not found";
            return 1;
        }
    }

    std::vector<std::string> labels;
    const auto around = m_path_labels.find(scope_state);
    if(around != m_path_labels.end()) {
        labels = around->second;
    }
    labels.push_back(
        verilog_scope.substr(scope_state.size(), verilog_scope.size() - scope_state.size() - 1));
    m_path_labels[verilog_scope] = labels;

    // Append the current dest mapping to the previous one.
    const std::string rename_suffix_mapping = rename_suffix_prev + "_" + rename_suffix;

    // Insert the current mapping into the scope map. A scope path may legally
    // be claimed twice: the alternative arms of ONE conditional generate
    // construct share their block names (IEEE 1800-2017 §27.5 — at most one
    // arm is instantiated), and this pass walks every arm because branch
    // selection runs later in the pipeline. Structural arm identity decides
    // it, not the derived renaming: arms may hold arbitrarily different
    // content (so their renamings legitimately differ), while two distinct
    // constructs — or plain blocks — sharing a name is a genuine collision
    // whatever renaming each happens to derive.
    auto owner = m_scope_owner.find(verilog_scope);
    if(owner != m_scope_owner.end()) {
        if(!are_alternatives(arm, owner->second.arm)) {
            LOG_ERROR << "scope " << verilog_scope << " is already declared in this scope";
            return 1;
        }
        // A sibling arm's claim: only one arm survives branch selection, so
        // keep the mapping of the arm being walked.
        m_scope_map[verilog_scope] = rename_suffix_mapping;
        owner->second = ScopeOwner{rename_suffix_mapping, arm};
        return 0;
    }

    m_scope_map.emplace(verilog_scope, rename_suffix_mapping);
    m_scope_owner.emplace(verilog_scope, ScopeOwner{rename_suffix_mapping, arm});

    return 0;
}

std::string LoopUnrolling::unrolled_name(const AST::HierLabel::ListPtr &labels,
                                         const std::string &name) const
{
    // Each loop on the path renamed what is under it, the outermost first.
    std::string path;
    std::string renamed = name;
    for(const AST::HierLabel::Ptr &label : *labels) {
        path += Generators::VerilogGenerator().render(label);
        const auto names = m_scope_names.find(path);
        if(names != m_scope_names.end()) {
            const auto found = names->second.find(renamed);
            if(found != names->second.end()) {
                renamed = found->second;
            }
        }
    }
    return renamed;
}

int LoopUnrolling::rename_scoped_identifiers(AST::Node::Ptr node, AST::Node::Ptr parent)
{
    if(!node) {
        return 0;
    }

    // Check for defparam first
    if(node->is_node_type(AST::NodeType::Defparam)) {
        const auto &defparam = AST::cast_to<AST::Defparam>(node);
        const auto &identifier = defparam->get_identifier();
        const auto &scope = identifier->get_hier();
        if(scope) {
            const auto &labellist = scope->get_labellist();
            if(labellist && labellist->size() >= 2) {
                const auto scope_str = Generators::VerilogGenerator().render(labellist->front());
                auto itfind = m_scope_map.find(scope_str);
                if(itfind != m_scope_map.end()) {
                    const auto path = std::make_shared<AST::HierLabel::List>();
                    path->push_back(labellist->front());
                    labellist->pop_front();
                    labellist->front()->set_name(
                        unrolled_name(path, labellist->front()->get_name()));
                }
            }
        }
        // nothing more to recurse
        return 0;
    }
    // Else check if identifier
    else if(node->is_node_type(AST::NodeType::Identifier)) {
        const auto &identifier = AST::cast_to<AST::Identifier>(node);
        const auto &scope = identifier->get_hier();
        if(scope) {
            const auto scope_str = Generators::VerilogGenerator().render(scope);
            auto itfind = m_scope_map.find(scope_str);
            if(m_plain_scopes.count(scope_str)) {
                // The block was not unrolled: it is still there with its
                // declarations, and the reference still names it.
                LOG_DEBUG_N(node) << "scope " << scope_str
                                  << " is a block outside any unrolled loop; reference left "
                                  << "as written";
            } else if(itfind != m_scope_map.end()) {
                identifier->set_name(unrolled_name(scope->get_labellist(), identifier->get_name()));
                // The path loses the loops. The blocks around them and inside
                // them are still there, under the label of their copy.
                const auto around = std::make_shared<AST::HierLabel::List>();
                std::string path;
                for(const auto &label : *scope->get_labellist()) {
                    path += Generators::VerilogGenerator().render(label);
                    const auto block = m_blocks.find(path);
                    if(block != m_blocks.end() && !block->second->get_scope().empty()) {
                        label->set_name(block->second->get_scope());
                        around->push_back(label);
                    }
                }
                scope->set_labellist(around);
                if(around->empty()) {
                    identifier->set_hier(nullptr);
                }
            } else if(names_unrolled_scope(scope_str, m_scope_map)) {
                // The stem names a block this pass just unrolled, but this
                // exact path was never created — an out-of-range index or a
                // misspelling. The block is gone, so nothing downstream can
                // bind it: diagnose it here, where the source scope is known.
                LOG_ERROR_N(node) << "hierarchical reference to '" << scope_str
                                  << "' names no scope of the unrolled block";
                return 1;
            } else {
                // Not a block scope of this module (the map holds every
                // block seen during the unroll walk): an instance path,
                // an interface-port member, or another foreign hierarchical
                // reference. Not this pass's jurisdiction — the flattener's
                // scope matching handles it.
                LOG_DEBUG_N(node) << "scope " << scope_str
                                  << " is not a local block scope; reference left as written";
            }
        }
        // nothing more to recurse
        return 0;
    }

    return recurse_in_childs(node, [this](AST::Node::Ptr n, AST::Node::Ptr p) {
        return rename_scoped_identifiers(n, p);
    });
}

bool LoopUnrolling::assigns(const AST::Node::Ptr &node, const std::string &name,
                            std::set<std::string> &visited, bool &deferred,
                            std::string &undeclared) const
{
    if(!node) {
        return false;
    }
    const auto writes = [&name](const AST::Node::Ptr &target) {
        auto lvalue = std::make_shared<AST::Lvalue>();
        lvalue->set_var(target->clone());
        const auto names = local_targets(lvalue);
        return std::find(names.begin(), names.end(), name) != names.end();
    };
    if(node->is_node_type(AST::NodeType::Lvalue)) {
        const auto &var = AST::cast_to<AST::Lvalue>(node)->get_var();
        if(var && writes(var)) {
            return true;
        }
    }
    if(node->is_node_category(AST::NodeType::Call)) {
        const auto call = AST::cast_to<AST::Call>(node);
        const auto found = (call->get_hier() || call->get_scope())
                               ? m_subroutines.end()
                               : m_subroutines.find(call->get_name());
        const auto &actuals = call->get_args();
        // The subroutine of a hierarchical call is known once the call
        // resolves, and the passes run again over the module then.
        if(call->get_hier() && actuals) {
            for(const AST::Node::Ptr &actual : *actuals) {
                if(actual && writes(actual)) {
                    deferred = true;
                    return true;
                }
            }
        }
        if(found == m_subroutines.end()) {
            // Only a variable, a select of one or a concatenation of them
            // can stand for an output formal.
            if(actuals) {
                for(const AST::Node::Ptr &actual : *actuals) {
                    if(actual &&
                       (actual->is_node_type(AST::NodeType::Identifier) ||
                        actual->is_node_category(AST::NodeType::Indirect) ||
                        actual->is_node_type(AST::NodeType::Concat)) &&
                       writes(actual)) {
                        undeclared = call->get_name();
                        return true;
                    }
                }
            }
        } else {
            const AST::Node::Ptr &subroutine = found->second;
            const std::vector<bool> written = written_formals(subroutine);
            if(actuals) {
                std::size_t position = 0;
                for(const AST::Node::Ptr &actual : *actuals) {
                    if(position < written.size() && written[position] && actual && writes(actual)) {
                        return true;
                    }
                    ++position;
                }
            }
            // Each activation of an automatic subroutine has its own
            // variables (IEEE 1800-2017 §13.3.1, §13.4.2): a recursive call
            // does not write the caller's copy of one.
            if(!has_own_copy(subroutine, name) && visited.insert(found->first).second &&
               assigns(subroutine, name, visited, deferred, undeclared)) {
                return true;
            }
        }
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        if(assigns(child, name, visited, deferred, undeclared)) {
            return true;
        }
    }
    return false;
}

LoopUnrolling::RangePtr LoopUnrolling::get_for_range(const AST::ForStatement::Ptr &for_node,
                                                     AST::Node::Ptr *exit_value)
{
    const AST::BlockingSubstitution::Ptr pre_subst = for_node->get_pre();
    if(!pre_subst) {
        LOG_WARNING_N(for_node) << "No pre-condition found, could not unroll loop";
        return nullptr;
    }

    const AST::BlockingSubstitution::Ptr post_subst = for_node->get_post();
    if(!post_subst) {
        LOG_WARNING_N(for_node) << "No post-condition found, could not unroll loop";
        return nullptr;
    }

    AST::Node::Ptr loop_cond = for_node->get_cond();
    if(!loop_cond) {
        LOG_WARNING_N(for_node) << "No condition found, could not unroll loop";
        return nullptr;
    }

    const std::string loop_pre_lvalue = LoopUnrolling::get_cond_lvalue(pre_subst);
    if(!loop_pre_lvalue.size()) {
        return nullptr;
    }

    const std::string loop_post_lvalue = LoopUnrolling::get_cond_lvalue(post_subst);
    if(!loop_post_lvalue.size()) {
        return nullptr;
    }

    if(loop_post_lvalue != loop_pre_lvalue) {
        LOG_WARNING_N(for_node) << "pre-condition and post-condition lvalues are different, "
                                << "could not unroll loop";
        return nullptr;
    }

    // The values of the variable are those its init and step give only
    // when the body leaves it alone; a body that assigns it sets the
    // iterations at run time, so the loop stays as written.
    // A genvar is never assigned in the generate block it steps (IEEE
    // 1800-2017 §27.4): only a procedural loop can have a body that
    // changes its iterations.
    const LoopFacts facts = m_procedural ? loop_facts(for_node) : LoopFacts();
    if(facts.declared_inside) {
        LOG_WARNING_N(for_node) << "the loop body declares another '" << loop_pre_lvalue
                                << "', could not unroll loop";
        return nullptr;
    }
    switch(facts.assigned) {
    case LoopFacts::Assigned::NO:
        break;
    case LoopFacts::Assigned::DEFERRED:
        LOG_DEBUG_N(for_node) << "the loop passes '" << loop_pre_lvalue
                              << "' to a hierarchical call, left until the call resolves";
        return nullptr;
    case LoopFacts::Assigned::YES:
        if(!facts.undeclared.empty()) {
            LOG_WARNING_N(for_node) << "the loop passes '" << loop_pre_lvalue << "' to '"
                                    << facts.undeclared << "', which the module does not "
                                    << "declare: it may assign it, could not unroll loop";
        } else {
            LOG_WARNING_N(for_node) << "the loop body assigns the loop variable '"
                                    << loop_pre_lvalue << "', could not unroll loop";
        }
        return nullptr;
    }

    // The loop variable holds each value at its declared width and sign.
    // When its type is not known it is taken as an integer.
    // A hierarchical name designates a variable of another scope.
    const auto &loop_identifier = AST::cast_to<AST::Identifier>(pre_subst->get_left()->get_var());
    const DeclaredTypes::Type *type = (loop_identifier->get_hier() || loop_identifier->get_scope())
                                          ? nullptr
                                          : m_types.find(loop_pre_lvalue);
    const bool real = !loop_identifier->get_hier() && !loop_identifier->get_scope() &&
                      m_types.is_real(loop_pre_lvalue);
    const auto assigned = [this, type, real](const ExpressionEvaluation::ReplaceMap &replace_map,
                                             const AST::Node::Ptr &rvalue) {
        ExpressionEvaluation evaluation(replace_map, m_function_map);
        if(type) {
            return DeclaredTypes::held(evaluation.evaluate_node_at(rvalue, type->width), *type);
        }
        return real ? evaluation.evaluate_as_real(rvalue) : evaluation.evaluate_assigned(rvalue);
    };

    // `i = '0` starts at zero whatever the width of i (IEEE 1800-2017
    // §5.7.1); '1, 'x and 'z depend on that width, unknown here.
    const auto pre_rvalue = LoopUnrolling::get_cond_rvalue(pre_subst);
    AST::Node::Ptr loop_pre_rvalue;
    if(pre_rvalue && pre_rvalue->is_node_type(AST::NodeType::UnbasedUnsizedConst) &&
       AST::cast_to<AST::UnbasedUnsizedConst>(pre_rvalue)->get_value() ==
           AST::UnbasedUnsizedConst::ValueEnum::ZERO) {
        loop_pre_rvalue = std::make_shared<AST::IntConstN>(
            10, -1, false, mpz_class(0), pre_rvalue->get_filename(), pre_rvalue->get_line());
        if(type) {
            loop_pre_rvalue = DeclaredTypes::held(loop_pre_rvalue, *type);
        }
    } else {
        loop_pre_rvalue = assigned(ExpressionEvaluation::ReplaceMap(), pre_rvalue);
    }
    if(!loop_pre_rvalue) {
        LOG_WARNING_N(for_node) << "pre-condition rvalue is not constant, could not unroll loop";
        return nullptr;
    }

    AST::Node::Ptr loop_post_rvalue = LoopUnrolling::get_cond_rvalue(post_subst);
    if(!loop_post_rvalue) {
        LOG_WARNING_N(for_node) << "no post condition given, could not unroll loop";
        return nullptr;
    }

    ExpressionEvaluation::ReplaceMap replace_map;
    replace_map[loop_pre_lvalue] = AST::cast_to<AST::Constant>(loop_pre_rvalue);

    RangePtr range = std::make_shared<Range>();
    range->first = loop_pre_lvalue;

    // The values the loop variable took. The condition and the step read
    // nothing else that changes: a value seen twice is a loop without end,
    // as a variable too narrow for its bound makes one (`reg [3:0] k`
    // with `k < 16`).
    std::set<mpz_class> seen;

    while(true) {
        const AST::Constant::Ptr &current = replace_map[loop_pre_lvalue];
        if(current->is_node_type(AST::NodeType::IntConstN)) {
            const mpz_class &value = AST::cast_to<AST::IntConstN>(current)->get_value();
            if(!seen.insert(value).second) {
                LOG_WARNING_N(for_node)
                    << "the loop variable '" << loop_pre_lvalue << "' takes the value "
                    << value.str() << " twice: the loop does not end, it is left intact";
                return nullptr;
            }
        }
        bool cond = false;
        if(!ExpressionEvaluation(replace_map, m_function_map).evaluate_truth(loop_cond, cond)) {
            LOG_WARNING_N(for_node) << "could not evaluate condition, loop not unrolled";
            return nullptr;
        }

        if(cond) {
            // The cap VariableFolding has, for the loops it interprets.
            const unsigned long cap = VariableFolding::max_unroll_iterations();
            if(range->second.size() >= cap) {
                LOG_WARNING_N(for_node) << "loop exceeded the unroll limit of " << cap
                                        << " iterations (non-terminating?); leaving it intact";
                return nullptr;
            }
            range->second.push_back(replace_map[loop_pre_lvalue]);
            AST::Node::Ptr eval = assigned(replace_map, loop_post_rvalue);
            if(!eval) {
                LOG_WARNING_N(for_node) << "could not evaluate post-condition, loop not unrolled";
                return nullptr;
            }
            if(eval->is_node_category(AST::NodeType::Constant)) {
                replace_map[loop_pre_lvalue] = AST::cast_to<AST::Constant>(eval);
            } else {
                LOG_WARNING_N(for_node)
                    << "post-condition evaluation is not constant, loop not unrolled";
                return nullptr;
            }
        } else {
            break;
        }
    }
    if(exit_value) {
        *exit_value = replace_map[loop_pre_lvalue];
    }
    return range;
}

std::string LoopUnrolling::get_cond_lvalue(const AST::BlockingSubstitution::Ptr &subst)
{
    const AST::Lvalue::Ptr lvalue = subst->get_left();
    if(!lvalue) {
        return "";
    }

    AST::Node::Ptr identifier = AST::cast_to<AST::Lvalue>(lvalue)->get_var();
    if(!identifier) {
        return "";
    }
    if(!identifier->is_node_category(AST::NodeType::Identifier)) {
        return "";
    }

    return AST::cast_to<AST::Identifier>(identifier)->get_name();
}

AST::Node::Ptr LoopUnrolling::get_cond_rvalue(const AST::BlockingSubstitution::Ptr &subst)
{
    const AST::Rvalue::Ptr rvalue = subst->get_right();
    if(!rvalue) {
        LOG_WARNING_N(subst) << "Rvalue is empty";
        return nullptr;
    }
    return rvalue->get_var();
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
