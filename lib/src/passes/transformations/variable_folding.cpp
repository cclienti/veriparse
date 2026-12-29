// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/variable_folding.hpp>
#include <veriparse/passes/transformations/param_value.hpp>
#include <functional>
#include <set>
#include <veriparse/passes/analysis/statement.hpp>
#include <veriparse/passes/transformations/ast_replace.hpp>
#include <veriparse/passes/transformations/jump_helpers.hpp>
#include <veriparse/passes/transformations/expression_evaluation.hpp>
#include <veriparse/passes/transformations/constant_folding.hpp>
#include <veriparse/generators/verilog_generator.hpp>
#include <veriparse/logger/logger.hpp>
#include <veriparse/AST/nodes.hpp>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

namespace
{

/// True if @p node still contains a jump (Break/Continue/Return) that constant
/// control-flow folding did not consume (i.e. one still guarded by an IfStatement)
/// — committing the unrolled block would then ignore that exit.
bool has_unresolved_loop_jump(const AST::Node::Ptr &node)
{
    if(is_jump_statement(node)) {
        return true;
    }
    if(!node) {
        return false;
    }
    AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        if(has_unresolved_loop_jump(child)) {
            return true;
        }
    }
    return false;
}

/// Erase from @p block's statement list, starting at index @p from (the region the
/// current loop iteration appended), the consumed jump and everything after it —
/// once the jump executed, those statements are unreachable (§12.8). Statements
/// before @p from belong to earlier iterations and are preserved (a consumed
/// `continue` does not truncate the iterations that follow it). When the jump sits
/// inside a nested block, the tail inside that block is erased instead.
void truncate_consumed_jump(const AST::Block::Ptr &block, std::size_t from)
{
    AST::Node::ListPtr stmts = block->get_statements();
    if(!stmts) {
        return;
    }
    auto it = stmts->begin();
    std::advance(it, std::min(from, stmts->size()));
    for(; it != stmts->end(); ++it) {
        if(is_jump_statement(*it)) {
            stmts->erase(it, stmts->end());
            return;
        }
    }
    // The jump may sit inside the last statement's nested block (execution stopped
    // there, so nothing was appended after it at this level).
    if(!stmts->empty() && stmts->back()->is_node_type(AST::NodeType::Block)) {
        truncate_consumed_jump(AST::cast_to<AST::Block>(stmts->back()), 0);
    }
}

/// Name of the variable that ultimately backs an lvalue written through a
/// bit-select/part-select chain (`f[0]`, `mem[i][j]`, …), or empty when the base
/// is not a plain identifier (e.g. a concatenation).
std::string lvalue_base_name(AST::Node::Ptr var)
{
    while(var && var->is_node_category(AST::NodeType::Indirect)) {
        var = AST::cast_to<AST::Indirect>(var)->get_var();
    }
    if(var && var->is_node_category(AST::NodeType::Identifier)) {
        return AST::cast_to<AST::Identifier>(var)->get_name();
    }
    return std::string();
}

// Replace each function call under @p node by its value. A call is an
// operand of its own: its value does not depend on the expression around
// it.
//
// @return false when a call has no constant value: the expression has
// none either, and is not to be evaluated again.
bool fold_calls(const AST::Node::Ptr &node, const AST::Node::Ptr &parent,
                ExpressionEvaluation &evaluation)
{
    if(!node) {
        return true;
    }
    if(node->is_node_type(AST::NodeType::FunctionCall)) {
        const AST::Node::Ptr value = evaluation.evaluate_node(node);
        if(!value || !value->is_node_category(AST::NodeType::Constant)) {
            return false;
        }
        parent->replace(node, value);
        return true;
    }
    if(node->is_node_type(AST::NodeType::Cond)) {
        // Only the operand selected is evaluated (IEEE 1800-2017 §11.4.11):
        // a call in the other one stays, and may not end at these values.
        const auto &cond = AST::cast_to<AST::Cond>(node);
        if(!fold_calls(cond->get_cond(), node, evaluation)) {
            return false;
        }
        bool first = false;
        if(evaluation.evaluate_truth(cond->get_cond(), first)) {
            return fold_calls(first ? cond->get_left() : cond->get_right(), node, evaluation);
        }
    }
    if(node->is_node_type(AST::NodeType::Land) || node->is_node_type(AST::NodeType::Lor)) {
        // Nor is the second operand of `&&` and `||` when the first one
        // gives the result (§11.3.5, §11.4.7).
        const auto &op = AST::cast_to<AST::Operator>(node);
        if(!fold_calls(op->get_left(), node, evaluation)) {
            return false;
        }
        if(ExpressionEvaluation::decided_by_first(node->get_node_type(),
                                                  evaluation.evaluate_node(op->get_left()))) {
            return true;
        }
        return fold_calls(op->get_right(), node, evaluation);
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        if(!fold_calls(child, node, evaluation)) {
            return false;
        }
    }
    return true;
}

// What tells one state of the interpreter from another, in a few bytes.
std::size_t state_digest(const VariableFolding::StateMap &state)
{
    std::string text;
    for(const auto &entry : state) {
        text += entry.first;
        text += '=';
        if(entry.second && entry.second->is_node_type(AST::NodeType::IntConstN)) {
            const auto &number = AST::cast_to<AST::IntConstN>(entry.second);
            text += std::to_string(number->get_size());
            text += number->get_sign() ? 's' : 'u';
            text += number->get_value().str();
        } else if(entry.second) {
            text += Generators::VerilogGenerator().render(entry.second);
        }
        text += ';';
    }
    return std::hash<std::string>()(text);
}

/// Temporary block accumulating the unrolled statements. Its inner list is
/// replaced whenever an executed statement folds (Block::replace and
/// pickup_statements allocate fresh lists), so the list must be re-fetched from
/// the block, never cached across an execute call.
AST::Block::Ptr make_unroll_block()
{
    return std::make_shared<AST::Block>(std::make_shared<AST::Node::List>(), "");
}

} // namespace

VariableFolding::VariableFolding(const FunctionMap &function_map) : m_function_map(function_map) {}

void VariableFolding::set_return_target(const std::string &name) { m_return_target = name; }

void VariableFolding::set_return_type(const DeclaredTypes::Type &type) { m_return_type = type; }

void VariableFolding::set_max_unroll_iterations(unsigned long max_iterations)
{
    s_max_unroll_iterations = max_iterations;
}

unsigned long VariableFolding::max_unroll_iterations() { return s_max_unroll_iterations; }

AST::Node::Ptr VariableFolding::get_state(const std::string &var_name, bool &matched)
{
    const auto &it = m_state_map.find(var_name);
    if(it != m_state_map.end()) {
        matched = true;
        return it->second->clone();
    }

    matched = false;
    return nullptr;
}

int VariableFolding::run(AST::Node::Ptr node)
{
    m_types.clear();
    m_types.collect(node);
    if(!m_return_target.empty() && (m_return_type.width != 0 || m_return_type.is_real)) {
        m_types.set(m_return_target, m_return_type);
    }
    return process(node, nullptr);
}

namespace
{
/// The variable of this scope an assignment writes whole, if any.
AST::Identifier::Ptr written_variable(const AST::Lvalue::Ptr &lvalue)
{
    const AST::Node::Ptr var = lvalue ? lvalue->get_var() : nullptr;
    if(!var || !var->is_node_type(AST::NodeType::Identifier)) {
        return nullptr;
    }
    const auto &identifier = AST::cast_to<AST::Identifier>(var);
    return identifier->get_hier() || identifier->get_scope() ? nullptr : identifier;
}
} // namespace

const DeclaredTypes::Type *VariableFolding::written_type(const AST::Lvalue::Ptr &lvalue) const
{
    const AST::Identifier::Ptr identifier = written_variable(lvalue);
    return identifier ? m_types.find(identifier->get_name()) : nullptr;
}

bool VariableFolding::writes_real(const AST::Lvalue::Ptr &lvalue) const
{
    const AST::Identifier::Ptr identifier = written_variable(lvalue);
    return identifier && m_types.is_real(identifier->get_name());
}

int VariableFolding::process(AST::Node::Ptr node, AST::Node::Ptr parent)
{
    if(node && node->is_node_type(AST::NodeType::Initial)) {
        m_state_map.clear();
        m_flow = Flow::Normal;

        auto initial = AST::cast_to<AST::Initial>(node);
        auto ret = execute(initial->get_statement(), node);
        if(ret) {
            return ret;
        }

        // Remove empty initial
        const auto &stmt = initial->get_statement();
        if(stmt) {
            if(stmt->get_node_type() == AST::NodeType::Block) {
                const auto &block = AST::cast_to<AST::Block>(stmt);
                if(block->get_statements() == nullptr) {
                    parent->replace(node, AST::Node::Ptr(nullptr));
                }
            }
        } else {
            if(parent) {
                parent->replace(node, AST::Node::Ptr(nullptr));
            }
        }

        return 0;
    }

    return recurse_in_childs(node);
}

namespace
{

/// What a statement evaluates before any statement it holds runs: the
/// header of a branch or a loop, and the whole of any other statement. A
/// block evaluates nothing of its own.
std::vector<AST::Node::Ptr> evaluated_here(const AST::Node::Ptr &node)
{
    switch(node->get_node_type()) {
    case AST::NodeType::Block:
    case AST::NodeType::SingleStatement:
        return {};
    case AST::NodeType::IfStatement:
        return {AST::cast_to<AST::IfStatement>(node)->get_cond()};
    case AST::NodeType::ForStatement: {
        const auto &loop = AST::cast_to<AST::ForStatement>(node);
        return {AST::to_node(loop->get_pre()), loop->get_cond(), AST::to_node(loop->get_post())};
    }
    case AST::NodeType::WhileStatement:
        return {AST::cast_to<AST::WhileStatement>(node)->get_cond()};
    case AST::NodeType::DoWhileStatement:
        return {AST::cast_to<AST::DoWhileStatement>(node)->get_cond()};
    case AST::NodeType::RepeatStatement:
        return {AST::cast_to<AST::RepeatStatement>(node)->get_times()};
    default:
        return {node};
    }
}

} // namespace

int VariableFolding::execute(AST::Node::Ptr node, AST::Node::Ptr parent)
{
    if(node) {
        // A system call that writes one of its arguments ($sscanf, $cast,
        // $readmemh): the value is not known, and the argument must keep the
        // name of its variable.
        // A branch or a loop is judged on what it evaluates itself: its
        // statements are, each in turn, when they run.
        {
            std::set<std::string> written;
            for(const auto &part : evaluated_here(node)) {
                Analysis::Statement::collect_system_writes(part, written);
            }
            if(!written.empty()) {
                give_up();
                return 0;
            }
        }
        switch(node->get_node_type()) {
        case AST::NodeType::Block:
        case AST::NodeType::SingleStatement:
            return execute_in_childs(node);

        case AST::NodeType::Var:
            return execute_variable_decl(AST::cast_to<AST::Var>(node));

        case AST::NodeType::BlockingSubstitution:
            return execute_blocking_substitution(AST::cast_to<AST::BlockingSubstitution>(node));

        case AST::NodeType::IfStatement:
            return execute_if(AST::cast_to<AST::IfStatement>(node), parent);

        // Jump statements (§12.8): raise the matching control-flow signal, which
        // the enclosing block / loop then acts on.
        case AST::NodeType::Return:
            return execute_return(AST::cast_to<AST::Return>(node));

        case AST::NodeType::Break:
            m_flow = Flow::Broke;
            return 0;

        case AST::NodeType::Continue:
            m_flow = Flow::Continued;
            return 0;

        case AST::NodeType::ForStatement:
            return execute_for(AST::cast_to<AST::ForStatement>(node), parent);

        case AST::NodeType::WhileStatement:
            return execute_while(AST::cast_to<AST::WhileStatement>(node), parent);

        case AST::NodeType::DoWhileStatement:
            return execute_do_while(AST::cast_to<AST::DoWhileStatement>(node), parent);

        case AST::NodeType::RepeatStatement:
            return execute_repeat(AST::cast_to<AST::RepeatStatement>(node), parent);

        // A statement call may be a neutral Call (task-vs-function unresolved at
        // parse time), a FunctionCall, a TaskCall or a SystemCall.
        case AST::NodeType::Call:
        case AST::NodeType::FunctionCall:
        case AST::NodeType::TaskCall:
        case AST::NodeType::SystemCall:
            return execute_call(node);

        // Declarations without a runtime value effect.
        case AST::NodeType::Port:
        case AST::NodeType::Param:
        case AST::NodeType::TypeParam:
        case AST::NodeType::Genvar:
            return 0;

        default:
            // A statement kind the interpreter does not model (case, delays,
            // event controls, forever, …) may assign anything: unknown by
            // default, not known by default (ADR-0005 §3.1.1).
            LOG_DEBUG_N(node) << "statement not modeled by the interpreter; "
                                 "giving up constant folding from here";
            give_up();
            return 0;
        }
    }
    return 0;
}

int VariableFolding::execute_in_childs(AST::Node::Ptr node)
{
    int ret = 0;
    AST::Node::ListPtr children = node->get_children();
    for(AST::Node::Ptr &child : *children) {
        ret += execute(child, node);
        // A jump (§12.8) makes the rest of this block/statement unreachable.
        if(m_flow != Flow::Normal) {
            break;
        }
    }
    return ret;
}

int VariableFolding::execute_variable_decl(AST::Var::Ptr var)
{
    if(!var->get_init()) {
        return 0;
    }

    const auto &id = std::make_shared<AST::Identifier>(var->get_filename(), var->get_line());
    id->set_name(var->get_name());

    const auto &lvalue = std::make_shared<AST::Lvalue>(var->get_filename(), var->get_line());
    lvalue->set_var(id);

    const auto &subst =
        std::make_shared<AST::BlockingSubstitution>(var->get_filename(), var->get_line());
    subst->set_left(lvalue);
    subst->set_right(AST::cast_to<AST::Rvalue>(var->get_init()->clone()));

    return execute_blocking_substitution(subst);
}

int VariableFolding::execute_blocking_substitution(AST::BlockingSubstitution::Ptr subst)
{
    // Streamed operands are only evaluated when the record passes the log filter,
    // and the original text must be captured before the analysis rewrites it.
    LOG_DEBUG_N(subst) << "folding [" << Generators::VerilogGenerator().render(subst->get_left())
                       << " = " << Generators::VerilogGenerator().render(subst->get_right()) << "]";

    const std::string lvalue_str = fold_lvalue_indices(subst->get_left());
    // A value held at no known width could be any value of that variable:
    // nothing is folded from here on.
    {
        const AST::Identifier::Ptr target = written_variable(subst->get_left());
        if(target && m_types.has_unknown_width(target->get_name())) {
            LOG_WARNING_N(subst) << "the width of '" << target->get_name()
                                 << "' does not evaluate here: what it holds is not folded";
            give_up();
            return 0;
        }
    }
    AST::Node::Ptr written;
    const AST::Identifier::Ptr written_name = written_variable(subst->get_left());
    const bool single = written_name && m_types.is_single(written_name->get_name());
    AST::Node::Ptr const_node =
        writes_real(subst->get_left())
            ? analyze_real_rvalue(subst->get_right(), single, &written)
            : analyze_rvalue(subst->get_right(), written_type(subst->get_left()), &written);
    // The statement keeps the integer constant, which its variable converts.
    if(writes_real(subst->get_left())) {
        const_node = ParamValue::as_real(const_node);
    }

    if(const_node) {
        LOG_DEBUG_N(subst) << "evaluated to [" << lvalue_str << " = "
                           << Generators::VerilogGenerator().render(const_node) << "]";
        subst->get_right()->set_var(written);
    }

    // A hierarchical lvalue (u1.sig, p.field, p.field[3]) writes a signal in
    // another scope: no local variable changes state, so the write is ignored
    // rather than tracked — or given up on — against its leaf name.
    {
        AST::Node::Ptr base = subst->get_left()->get_var();
        while(base && base->is_node_category(AST::NodeType::Indirect)) {
            base = AST::cast_to<AST::Indirect>(base)->get_var();
        }
        if(base && base->is_node_category(AST::NodeType::Identifier) &&
           AST::cast_to<AST::Identifier>(base)->get_hier()) {
            return 0;
        }
    }

    const auto &lvar = subst->get_left()->get_var();
    if(lvar && lvar->is_node_category(AST::NodeType::Identifier)) {
        // Whole-variable write: track the new value, or forget the variable when
        // the rvalue does not fold — never keep the stale previous value.
        const std::string name = AST::cast_to<AST::Identifier>(lvar)->get_name();
        if(const_node) {
            m_state_map[name] = const_node;
        } else {
            m_state_map.erase(name);
        }
        return 0;
    }

    // Partial-value write (bit/part-select): the rest of the base variable keeps
    // its bits but the whole-variable value is no longer known.
    const std::string base = lvalue_base_name(lvar);
    if(base.empty()) {
        give_up(); // lvalue shape not modeled (e.g. a concatenation)
        return 0;
    }
    m_state_map.erase(base);
    return 0;
}

int VariableFolding::execute_if(AST::IfStatement::Ptr ifstmt, AST::Node::Ptr parent)
{
    int ret = 0;

    auto expr = ParamValue::as_condition(analyze_expression(ifstmt->get_cond()));

    if(expr && expr->is_node_type(AST::NodeType::IntConstN)) {
        ifstmt->set_cond(expr);
        auto cond = AST::cast_to<AST::IntConstN>(expr);
        AST::Node::Ptr selected_stmt;

        if(cond->get_value() != 0) {
            selected_stmt = ifstmt->get_true_statement();
        } else {
            selected_stmt = ifstmt->get_false_statement();
        }

        ret = execute(selected_stmt, ifstmt);
        pickup_statements(parent, ifstmt, selected_stmt);
    } else {
        // Either branch may run and assign anything (ADR-0005 §3.1.1).
        LOG_DEBUG_N(ifstmt) << "if condition does not fold to a constant; "
                               "giving up constant folding from here";
        give_up();
    }

    return ret;
}

int VariableFolding::execute_return(AST::Return::Ptr node)
{
    // `return expr;` sets the function result (the function-name variable, §13.4);
    // `return;` (task / void function) only signals the exit.
    if(node->get_value() && !m_return_target.empty()) {
        const auto &id = std::make_shared<AST::Identifier>(node->get_filename(), node->get_line());
        id->set_name(m_return_target);

        const auto &lvalue = std::make_shared<AST::Lvalue>(node->get_filename(), node->get_line());
        lvalue->set_var(id);

        const auto &rvalue = std::make_shared<AST::Rvalue>(node->get_filename(), node->get_line());
        rvalue->set_var(node->get_value()->clone());

        const auto &subst =
            std::make_shared<AST::BlockingSubstitution>(node->get_filename(), node->get_line());
        subst->set_left(lvalue);
        subst->set_right(rvalue);

        execute_blocking_substitution(subst);
    }

    m_flow = Flow::Returned;
    return 0;
}

int VariableFolding::execute_loop_body(AST::Node::Ptr body, AST::Block::Ptr block)
{
    int ret = 0;

    // Block::replace allocates a fresh statement list on every call, so an
    // execute() that unrolls a nested loop (or folds an inner `if`) orphans any
    // list pointer held across it — dropping statements appended afterwards. So
    // re-fetch the current list (recreating one if a fold nulled it) before each
    // append.
    auto append = [&](const AST::Node::Ptr &stmt) {
        AST::Node::ListPtr stmts = block->get_statements();
        if(!stmts) {
            stmts = std::make_shared<AST::Node::List>();
            block->set_statements(stmts);
        }
        stmts->push_back(stmt);
    };

    // Statements already in the block belong to earlier iterations; a jump raised
    // below only truncates from here on.
    const std::size_t iteration_start =
        block->get_statements() ? block->get_statements()->size() : 0;

    if(body->is_node_type(AST::NodeType::Block)) {
        for(const auto &stmt : *AST::cast_to<AST::Block>(body)->get_statements()) {
            append(stmt);
            ret += execute(stmt, block);
            if(m_flow != Flow::Normal) {
                break; // the rest of this iteration is unreachable (§12.8)
            }
        }
    } else {
        append(body);
        ret += execute(body, block);
    }

    // A consumed jump and the statements it made unreachable (the tail of its own
    // branch) must not survive in the unrolled output.
    if(m_flow != Flow::Normal) {
        truncate_consumed_jump(block, iteration_start);
    }

    return ret;
}

bool VariableFolding::finalize_unrolled_loop(AST::Node::Ptr node, AST::Node::Ptr parent,
                                             AST::Block::Ptr block)
{
    // Consumed jumps were truncated as they executed; a jump still present is one
    // guarded by a non-constant condition, so the unrolling cannot be committed.
    if(has_unresolved_loop_jump(block)) {
        LOG_WARNING_N(node) << "loop body has a jump that did not fold to a constant; "
                               "leaving the loop for later lowering";
        give_up();
        return true;
    }

    pickup_statements(parent, node, block);
    return false;
}

bool VariableFolding::stop_after_iteration()
{
    if(m_flow == Flow::Returned) {
        return true; // propagate the return outward
    }
    if(m_flow == Flow::Broke) {
        m_flow = Flow::Normal; // the loop consumes the break
        return true;
    }
    m_flow = Flow::Normal; // clears a Continued signal
    return false;
}

void VariableFolding::give_up()
{
    // A construct the interpreter could not fully resolve may have assigned
    // anything: drop the whole value map (no per-construct erase list to keep
    // exhaustive) and mark the run, so nothing downstream folds to a stale value
    // and no caller certifies a constant fold (ADR-0005 §3.1.1).
    m_state_map.clear();
    m_fully_interpreted = false;
    m_flow = Flow::Normal;
}

bool VariableFolding::loop_cap_reached(unsigned long iteration, const AST::Node::Ptr &node)
{
    if(iteration < s_max_unroll_iterations) {
        return false;
    }
    LOG_WARNING_N(node) << "loop exceeded the unroll limit of " << s_max_unroll_iterations
                        << " iterations (non-terminating?); leaving it intact";
    give_up();
    return true;
}

bool VariableFolding::loop_state_repeats(std::set<std::size_t> &seen, const AST::Node::Ptr &node)
{
    // The interpreter is deterministic: entering an iteration in a state it
    // was in before, it comes back to it for ever. A variable too narrow for
    // its bound makes such a loop (`reg [3:0] k` with `k < 16`).
    if(seen.insert(state_digest(m_state_map)).second) {
        return false;
    }
    LOG_WARNING_N(node) << "the loop comes back to a state it was in: it does not end, "
                        << "it is left intact";
    give_up();
    return true;
}

AST::IntConstN::Ptr VariableFolding::analyze_loop_constant(const AST::Node::Ptr &expr,
                                                           const AST::Node::Ptr &node,
                                                           const char *what, bool is_condition)
{
    const AST::Node::Ptr value = expr ? analyze_expression(expr) : nullptr;
    const AST::Node::Ptr folded =
        is_condition ? ParamValue::as_condition(value) : ParamValue::as_integral(value);
    if(folded && folded->is_node_type(AST::NodeType::IntConstN)) {
        return AST::cast_to<AST::IntConstN>(folded);
    }
    LOG_WARNING_N(node) << what << " cannot be evaluated during loop unrolling";
    give_up();
    return nullptr;
}

int VariableFolding::execute_for(AST::ForStatement::Ptr node, AST::Node::Ptr parent)
{
    int ret = 0;

    if(!node) {
        return ret;
    }

    const auto &block = make_unroll_block();

    if(node->get_pre()) {
        ret += execute(node->get_pre(), node);
    }

    std::set<std::size_t> seen;

    for(unsigned long iteration = 0;; ++iteration) {
        // The condition is tested before every iteration, including the first: a
        // zero-trip loop executes nothing.
        const auto &cond =
            analyze_loop_constant(node->get_cond() ? node->get_cond()->clone() : nullptr, node,
                                  "for loop condition", true);
        if(!cond) {
            return ret;
        }
        if(cond->get_value() == 0) {
            break;
        }
        if(loop_state_repeats(seen, node) || loop_cap_reached(iteration, node)) {
            return ret;
        }

        ret += execute_loop_body(node->get_statement()->clone(), block);

        // A jump ends this iteration; `break`/`return` also end the loop, while
        // `continue` still runs the post-update and re-tests the condition.
        if(stop_after_iteration()) {
            break;
        }

        if(node->get_post()) {
            ret += execute(node->get_post()->clone(), node);
        }
    }

    finalize_unrolled_loop(node, parent, block);
    return ret;
}

int VariableFolding::execute_while(AST::WhileStatement::Ptr node, AST::Node::Ptr parent)
{
    int ret = 0;

    if(!node) {
        return ret;
    }

    const auto &block = make_unroll_block();

    std::set<std::size_t> seen;

    for(unsigned long iteration = 0;; ++iteration) {
        // The condition is tested before every iteration, including the first.
        const auto &cond =
            analyze_loop_constant(node->get_cond() ? node->get_cond()->clone() : nullptr, node,
                                  "while loop condition", true);
        if(!cond) {
            return ret;
        }
        if(cond->get_value() == 0) {
            break;
        }
        if(loop_state_repeats(seen, node) || loop_cap_reached(iteration, node)) {
            return ret;
        }

        ret += execute_loop_body(node->get_statement()->clone(), block);

        // `break`/`return` end the loop; `continue` just re-tests the condition.
        if(stop_after_iteration()) {
            break;
        }
    }

    finalize_unrolled_loop(node, parent, block);
    return ret;
}

int VariableFolding::execute_do_while(AST::DoWhileStatement::Ptr node, AST::Node::Ptr parent)
{
    int ret = 0;

    if(!node) {
        return ret;
    }

    const auto &block = make_unroll_block();

    std::set<std::size_t> seen;

    for(unsigned long iteration = 0;; ++iteration) {
        if(loop_state_repeats(seen, node) || loop_cap_reached(iteration, node)) {
            return ret;
        }

        if(node->get_statement()) {
            ret += execute_loop_body(node->get_statement()->clone(), block);
        }

        // `break`/`return` end the loop; `continue` goes on to the test
        // (IEEE 1800-2017 §12.8), which follows every iteration (§12.7.5).
        if(stop_after_iteration()) {
            break;
        }

        const auto &cond =
            analyze_loop_constant(node->get_cond() ? node->get_cond()->clone() : nullptr, node,
                                  "do-while loop condition", true);
        if(!cond) {
            return ret;
        }
        if(cond->get_value() == 0) {
            break;
        }
    }

    finalize_unrolled_loop(node, parent, block);
    return ret;
}

int VariableFolding::execute_repeat(AST::RepeatStatement::Ptr node, AST::Node::Ptr parent)
{
    int ret = 0;

    if(!node) {
        return ret;
    }

    // The count is folded in place, so a repeat left intact keeps the folded
    // expression.
    const auto &times = analyze_loop_constant(node->get_times(), node, "repeat count", false);
    if(!times) {
        return ret;
    }

    if(times->get_value() > mpz_class(s_max_unroll_iterations)) {
        loop_cap_reached(s_max_unroll_iterations, node);
        return ret;
    }

    const auto &block = make_unroll_block();

    for(mpz_class i = 0; i < times->get_value(); i++) {
        ret += execute_loop_body(node->get_statement()->clone(), block);

        // `break`/`return` end the loop; `continue` moves to the next count.
        if(stop_after_iteration()) {
            break;
        }
    }

    finalize_unrolled_loop(node, parent, block);
    return ret;
}

int VariableFolding::execute_call(AST::Node::Ptr node)
{
    // A statement call — task, function called as a statement, or a call still
    // unresolved — can write its output arguments and any variable in scope
    // (ADR-0005 §3.1.1). Its arguments are left untouched: an actual may be an
    // output writeback target that folding to a constant would destroy. The
    // whole Call category is matched so a FunctionCall re-tagged by name
    // resolution stays as conservative as the neutral form it replaced.
    if(node->is_node_category(AST::NodeType::Call)) {
        LOG_DEBUG_N(node) << "statement call side effects are not modeled; "
                             "giving up constant folding from here";
        give_up();
        return 0;
    }

    // Only a SystemCall that writes no argument reaches this point: folding
    // them is safe.
    if(!node->is_node_type(AST::NodeType::SystemCall)) {
        LOG_ERROR_N(node) << "VariableFolding: unknown node type";
        return 1;
    }
    // $strobe and $monitor read their arguments later, once they may have
    // another value.
    if(Analysis::Statement::reads_arguments_later(
           AST::cast_to<AST::SystemCall>(node)->get_syscall())) {
        return 0;
    }
    AST::Node::ListPtr args = AST::cast_to<AST::SystemCall>(node)->get_args();

    if(args) {
        for(auto arg : *args) {
            ASTReplace::replace_identifier(arg, m_state_map, node);
            auto expr = ExpressionEvaluation(m_function_map).evaluate_node(arg);
            if(expr) {
                node->replace(arg, expr);
            }
        }
    }

    return 0;
}

AST::Node::Ptr VariableFolding::analyze_rvalue(AST::Rvalue::Ptr rvalue,
                                               const DeclaredTypes::Type *type,
                                               AST::Node::Ptr *written)
{
    ASTReplace::replace_identifier(AST::to_node(rvalue), m_state_map);
    ExpressionEvaluation evaluation(m_function_map);
    if(type && rvalue->get_var()) {
        // The expression is evaluated twice below: its calls only once, in
        // a copy, so that a statement that does not fold stays as written.
        const AST::Rvalue::Ptr copy = AST::cast_to<AST::Rvalue>(rvalue->clone());
        if(!fold_calls(copy->get_var(), copy, evaluation)) {
            return nullptr;
        }
        // The variable holds the value at its own width and sign (IEEE
        // 1800-2017 §10.7, §11.8.1). The statement keeps the constant that
        // reads the same in every context, when there is one.
        const AST::Node::Ptr held =
            DeclaredTypes::held(evaluation.evaluate_node_at(copy->get_var(), type->width), *type);
        if(written && held) {
            const AST::Node::Ptr plain = evaluation.evaluate_any_context(copy->get_var());
            *written = plain ? plain : held;
        }
        return held;
    }
    // The type of the variable is not known: it is taken as an integer.
    const AST::Node::Ptr value = evaluation.evaluate_assigned(rvalue->get_var());
    if(written) {
        *written = value;
    }
    return value;
}

AST::Node::Ptr VariableFolding::analyze_real_rvalue(AST::Rvalue::Ptr rvalue, bool single,
                                                    AST::Node::Ptr *written)
{
    ASTReplace::replace_identifier(AST::to_node(rvalue), m_state_map);
    AST::Node::Ptr value = ExpressionEvaluation(m_function_map).evaluate_as_real(rvalue->get_var());
    if(value && single) {
        // A shortreal holds the value in single precision (IEEE 1800-2017
        // §6.12).
        const double real = AST::cast_to<AST::FloatConst>(value)->get_value();
        value = std::make_shared<AST::FloatConst>(static_cast<double>(static_cast<float>(real)),
                                                  value->get_filename(), value->get_line());
    }
    if(written) {
        *written = value;
    }
    return value;
}

std::string VariableFolding::fold_lvalue_indices(AST::Lvalue::Ptr lvalue)
{
    const auto &var = lvalue->get_var();

    switch(var->get_node_type()) {
    case AST::NodeType::Pointer:
        ASTReplace::replace_identifier(AST::cast_to<AST::Pointer>(var)->get_ptr(), m_state_map,
                                       var);
        break;

    case AST::NodeType::Partselect: {
        auto part = AST::cast_to<AST::Partselect>(var);
        ASTReplace::replace_identifier(part->get_msb(), m_state_map, var);
        ASTReplace::replace_identifier(part->get_lsb(), m_state_map, var);
    } break;

    case AST::NodeType::PartselectIndexed:
    case AST::NodeType::PartselectPlusIndexed:
    case AST::NodeType::PartselectMinusIndexed: {
        auto part = AST::cast_to<AST::PartselectIndexed>(var);
        ASTReplace::replace_identifier(part->get_index(), m_state_map, var);
        ASTReplace::replace_identifier(part->get_size(), m_state_map, var);
    } break;

    default:
        break;
    }

    ConstantFolding().run(AST::to_node(lvalue));
    return Generators::VerilogGenerator().render(lvalue->get_var());
}

AST::Node::Ptr VariableFolding::analyze_expression(AST::Node::Ptr expr)
{
    // A condition or a loop count is self-determined.
    auto rvalue = std::make_shared<AST::Rvalue>(expr);
    ASTReplace::replace_identifier(AST::to_node(rvalue), m_state_map);
    return ExpressionEvaluation(m_function_map).evaluate_node(rvalue->get_var());
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
