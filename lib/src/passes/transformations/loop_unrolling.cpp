// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/loop_unrolling.hpp>
#include <veriparse/passes/transformations/ast_replace.hpp>
#include <veriparse/passes/transformations/jump_helpers.hpp>
#include <veriparse/passes/transformations/annotate_declaration.hpp>
#include <veriparse/passes/transformations/expression_evaluation.hpp>
#include <veriparse/passes/transformations/variable_folding.hpp>
#include <veriparse/generators/verilog_generator.hpp>
#include <veriparse/logger/logger.hpp>

#include <cctype>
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

/// True if the loop under @p parent carries `(* veriparse_no_unroll *)`: the
/// attribute keeps the loop rolled for a downstream behavioural lowering
/// (ADR-0014 §7.2). The parser binds statement attributes structurally, so the
/// loop's parent is the Pragmalist holding them.
bool keeps_rolled(const AST::Node::Ptr &parent)
{
    if(!parent || !parent->is_node_type(AST::NodeType::Pragmalist)) {
        return false;
    }
    const auto &pragmas = AST::cast_to<AST::Pragmalist>(parent)->get_pragmas();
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
                if(c && c->get_statement()) {
                    arms.insert(c->get_statement().get());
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

LoopUnrolling::LoopUnrolling(const FunctionMap &function_map) : m_function_map(function_map) {}

LoopUnrolling::LoopUnrolling(Analysis::UniqueDeclaration::IdentifierSet pre_declared)
{
    m_scope_declared = std::move(pre_declared);
}

int LoopUnrolling::run(AST::Node::Ptr node)
{
    m_types.clear();
    m_types.collect(node);
    return process(node, nullptr);
}

int LoopUnrolling::process(AST::Node::Ptr node, AST::Node::Ptr parent)
{
    int ret;

    m_scope_map.clear();
    m_plain_scopes.clear();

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

int LoopUnrolling::unroll_iteration(const AST::Node::Ptr &loop, const AST::Node::ListPtr &stmts,
                                    const std::string &src_scope, const std::string &scope_state,
                                    const std::string &dest_scope,
                                    const AST::Node::ListPtr &unrolled_stmts, const AST::Node *arm)
{
    const std::string new_scope_state = scope_state + src_scope + ".";
    if(map_scope(new_scope_state, scope_state, dest_scope, arm)) {
        LOG_ERROR_N(loop) << "error during scope mapping";
        return 1;
    }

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

    unrolled_stmts->splice(unrolled_stmts->end(), *block_tmp->get_statements());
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

    if(node->is_node_type(AST::NodeType::ForStatement) && !keeps_rolled(parent)) {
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
        LoopUnrolling::RangePtr for_range = LoopUnrolling::get_for_range(for_node);
        if(for_range) {
            LOG_TRACE_N(for_node) << print_for_range(*for_range);

            const AST::Node::ListPtr stmts = body_statement_list(for_node->get_statement());

            // Replace the loop identifier in unrolled statements and annotate declarations
            AST::Node::ListPtr unrolled_stmts = std::make_shared<AST::Node::List>();
            AnnotateDeclaration annotate;

            for(AST::Node::Ptr p : for_range->second) {
                auto stmts_copy = AST::Node::clone_list(stmts);

                ASTReplace::replace_identifier(stmts_copy, for_range->first, p);

                const std::string loop_value = loop_value_text(p);
                const std::string src_scope = scope + "[" + loop_value + "]";
                const std::string dest_scope = for_range->first + "_" + loop_value_name(p);

                // We put the stmts vector in a AST::Block in order to
                // annotate all stmts at a time.
                const std::string replace = std::string("$&_") + dest_scope;
                annotate.set_search_replace("^.*$", replace);
                AST::Block::Ptr block = std::make_shared<AST::Block>(stmts_copy, "");
                annotate.run(block);
                // The declarations of the body have a name of their own in
                // each iteration: a loop nested in it finds their type.
                m_types.collect_renamed(block);

                if(unroll_iteration(node, stmts_copy, src_scope, scope_state, dest_scope,
                                    unrolled_stmts, arm)) {
                    return 1;
                }
            }

            return install_unrolled(parent, node, unrolled_stmts, lower_break_after);
        }
    }

    else if(node->is_node_type(AST::NodeType::RepeatStatement) && !keeps_rolled(parent)) {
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

        AST::Node::Ptr times_node =
            ExpressionEvaluation(m_function_map).evaluate_node(repeat_node->get_times());
        const unsigned long cap = VariableFolding::max_unroll_iterations();
        if(times_node && times_node->is_node_type(AST::NodeType::IntConstN) &&
           AST::cast_to<AST::IntConstN>(times_node)->get_value() > mpz_class(cap)) {
            LOG_WARNING_N(node) << "loop exceeded the unroll limit of " << cap
                                << " iterations; leaving it intact";
        } else if(times_node && times_node->is_node_type(AST::NodeType::IntConstN)) {
            AST::IntConstN::Ptr times = AST::cast_to<AST::IntConstN>(times_node);
            // A count that is not positive runs the body no time (IEEE
            // 1800-2017 §12.7.2).
            const unsigned long count =
                times->get_value() > 0 ? times->get_value().convert_to<unsigned long>() : 0;

            const AST::Node::ListPtr stmts = body_statement_list(repeat_node->get_statement());

            AST::Node::ListPtr unrolled_stmts = std::make_shared<AST::Node::List>();
            for(unsigned long x = 0; x < count; x++) {
                AST::Node::ListPtr stmts_copy = AST::Node::clone_list(stmts);

                const std::string loop_value = std::to_string(x);
                const std::string src_scope = scope + "[" + loop_value + "]";

                if(unroll_iteration(node, stmts_copy, src_scope, scope_state, loop_value,
                                    unrolled_stmts, arm)) {
                    return 1;
                }
            }

            return install_unrolled(parent, node, unrolled_stmts, lower_break_after);
        } else {
            LOG_WARNING_N(node) << "non integer repeat";
        }
    }

    std::string new_scope_state = scope_state;
    if(node->is_node_type(AST::NodeType::Block)) {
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
    }

    // Descending into a conditional: its branches are the ARMS of one
    // construct (§27.5) and may share their block names. Register each arm
    // with its construct so map_scope can tell a sibling-arm re-claim from a
    // real collision; the condition operands are not arms.
    const std::set<const AST::Node *> arms = conditional_arms(node);
    if(!arms.empty()) {
        for(const AST::Node *a : arms) {
            m_arm_construct[a] = node.get();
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
    const AST::Node *construct = arm ? m_arm_construct[arm] : nullptr;
    auto owner = m_scope_owner.find(verilog_scope);
    if(owner != m_scope_owner.end()) {
        const bool sibling_arm = arm && owner->second.arm && owner->second.arm != arm &&
                                 construct && owner->second.construct == construct;
        if(!sibling_arm) {
            LOG_ERROR << "scope " << verilog_scope << " is already declared in this scope";
            return 1;
        }
        // A sibling arm's claim: only one arm survives branch selection, so
        // keep the mapping of the arm being walked.
        m_scope_map[verilog_scope] = rename_suffix_mapping;
        owner->second = ScopeOwner{rename_suffix_mapping, arm, construct};
        return 0;
    }

    m_scope_map.emplace(verilog_scope, rename_suffix_mapping);
    m_scope_owner.emplace(verilog_scope, ScopeOwner{rename_suffix_mapping, arm, construct});

    return 0;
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
                    labellist->pop_front();
                    const auto new_name = labellist->front()->get_name() + itfind->second;
                    labellist->front()->set_name(new_name);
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
                identifier->set_hier(nullptr);
                const auto new_name = identifier->get_name() + itfind->second;
                identifier->set_name(new_name);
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

    auto recurse_fct = [this](AST::Node::Ptr n, AST::Node::Ptr p) {
        return rename_scoped_identifiers(n, p);
    };
    return recurse_in_childs(node, recurse_fct);
}

LoopUnrolling::RangePtr LoopUnrolling::get_for_range(const AST::ForStatement::Ptr &for_node)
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

    // The loop variable holds each value at its declared width and sign.
    // When its type is not known it is taken as an integer.
    // A hierarchical name designates a variable of another scope.
    const auto &loop_identifier = AST::cast_to<AST::Identifier>(pre_subst->get_left()->get_var());
    const DeclaredTypes::Type *type = (loop_identifier->get_hier() || loop_identifier->get_scope())
                                          ? nullptr
                                          : m_types.find(loop_pre_lvalue);
    const auto assigned = [this, type](const ExpressionEvaluation::ReplaceMap &replace_map,
                                       const AST::Node::Ptr &rvalue) {
        ExpressionEvaluation evaluation(replace_map, m_function_map);
        return type ? DeclaredTypes::held(evaluation.evaluate_node_at(rvalue, type->width), *type)
                    : evaluation.evaluate_assigned(rvalue);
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
        AST::Node::Ptr cond_eval =
            ExpressionEvaluation(replace_map, m_function_map).evaluate_node(loop_cond);
        if(!cond_eval) {
            LOG_WARNING_N(for_node) << "could not evaluate condition, loop not unrolled";
            return nullptr;
        }

        bool cond;

        if(cond_eval->is_node_type(AST::NodeType::FloatConst)) {
            AST::FloatConst::Ptr fconst = AST::cast_to<AST::FloatConst>(cond_eval);
            cond = fconst->get_value() != 0;
        } else if(cond_eval->is_node_type(AST::NodeType::IntConstN)) {
            AST::IntConstN::Ptr iconst = AST::cast_to<AST::IntConstN>(cond_eval);
            cond = iconst->get_value() != 0;
        } else {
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
