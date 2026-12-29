// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/implicit_fsm_elaboration.hpp>
#include <veriparse/passes/transformations/subroutine_port_normalizer.hpp>
#include <veriparse/passes/transformations/declaration_hoisting.hpp>
#include <veriparse/passes/transformations/fsm_assertion_lowering.hpp>
#include <veriparse/passes/transformations/fsm_local_types.hpp>
#include <veriparse/passes/transformations/fsm_loop_lowering.hpp>
#include <veriparse/passes/transformations/fsm_task_inliner.hpp>
#include <veriparse/passes/transformations/loop_unrolling.hpp>
#include <veriparse/passes/transformations/scope_resolution.hpp>
#include <veriparse/passes/transformations/expression_evaluation.hpp>
#include <veriparse/passes/transformations/param_value.hpp>
#include <veriparse/passes/analysis/module.hpp>
#include <veriparse/generators/verilog_generator.hpp>
#include <veriparse/misc/string_utils.hpp>
#include <veriparse/logger/logger.hpp>

#include <algorithm>
#include <cctype>
#include <functional>
#include <map>
#include <set>
#include "implicit_fsm_detail.hpp"

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

using namespace FsmDetail;

namespace
{

// Helpers of this unit alone, moved out of the shared header.

/// §10.1: a labelled cut-point-free block that is itself one arm of a fork
/// does not delimit a state alone — naming the state after one arm would be
/// wrong on the paths that take the other, so the name is dropped, loudly.
void warn_fork_arm_label(const AST::Node::Ptr &arm)
{
    if(!arm || !arm->is_node_type(AST::NodeType::Block)) {
        return;
    }
    const auto &label = AST::cast_to<AST::Block>(arm)->get_scope();
    if(label.empty() || contains_event_statement(arm)) {
        return;
    }
    LOG_WARNING_N(arm) << "label '" << label << "' sits on one arm of a fork: it does "
                       << "not delimit a state alone, so the name is dropped";
}
/// Whether the subtree holds a `<=`.
bool contains_commit(const AST::Node::Ptr &node)
{
    if(!node) {
        return false;
    }
    if(node->is_node_type(AST::NodeType::NonblockingSubstitution)) {
        return true;
    }
    const auto &children = node->get_children();
    for(const auto &child : *children) {
        if(contains_commit(child)) {
            return true;
        }
    }
    return false;
}

/// Whether the subtree holds a break or continue: a jump transfers control,
/// so a branch carrying one forks the path walk even with no cut point in
/// its arms (§8). A jump bound to a loop nested inside the branch would be
/// a false positive, but such a loop holds cut points of its own, so the
/// branch forks regardless.
bool contains_jump(const AST::Node::Ptr &node)
{
    if(!node) {
        return false;
    }
    if(node->is_node_type(AST::NodeType::Break) || node->is_node_type(AST::NodeType::Continue)) {
        return true;
    }
    const auto &children = node->get_children();
    for(const auto &child : *children) {
        if(contains_jump(child)) {
            return true;
        }
    }
    return false;
}

} // namespace

int ImplicitFsmElaboration::process(AST::Node::Ptr node, AST::Node::Ptr parent)
{
    if(!node) {
        return 0;
    }

    if(!node->is_node_type(AST::NodeType::Module)) {
        return recurse_in_childs(node);
    }

    const auto &module = AST::cast_to<AST::Module>(node);
    const auto &items = module->get_items();
    if(!items) {
        return 0;
    }

    // The checks and the lowering below read the arguments of a task from
    // its argument list.
    if(!collect_marked(module).empty() && SubroutinePortNormalizer().run(node)) {
        return 1;
    }

    // Marked processes are collected first: replacing an item invalidates
    // iteration, and the count decides the prefix — several processes get an
    // ordinal each, one shared prefix would collide by construction (§10).
    std::vector<std::pair<AST::Pragmalist::Ptr, AST::Initial::Ptr>> marked;
    int ret = 0;

    for(const auto &pair : collect_marked(module)) {
        const auto &pragmalist = pair.first;
        const auto &stmt = pair.second;
        {
            if(stmt->is_node_type(AST::NodeType::Initial)) {
                warn_unknown_attributes(pragmalist);
                marked.emplace_back(pragmalist, AST::cast_to<AST::Initial>(stmt));
            } else if(stmt->is_node_category(AST::NodeType::Always)) {
                if(contains_event_statement(AST::cast_to<AST::Always>(stmt)->get_statement())) {
                    LOG_ERROR_N(stmt) << "(* veriparse_fsm *) on an always process holding "
                                      << "event controls: not compiled — rewrite the body as "
                                      << "'initial forever begin ... end' and drop the senslist";
                    ret += 1;
                } else {
                    LOG_WARNING_N(stmt)
                        << "(* veriparse_fsm *) has no effect: this process is already RTL";
                }
            } else {
                LOG_ERROR_N(stmt) << "(* veriparse_fsm *) on an item that is not a "
                                  << "process: there is nothing to compile";
                ret += 1;
            }
        }
    }

    if(ret) {
        return ret;
    }
    if(!marked.empty() && check_static_storage(module)) {
        return 1;
    }

    // §7.4: every task call of the marked processes inlines first — its
    // own pass, so the structural pre-lowering is runnable and testable
    // on its own; the induced commits arrive as pragma markers this
    // pass adopts per process. Running it here keeps every driver and
    // caller working unchanged, and a pipeline that already ran it costs
    // one no-op.
    // Before it, the types it declares in the module lose the names that
    // have no declaration there (ADR-0030 §5).
    if(FsmLocalTypes().run(node)) {
        return 1;
    }
    if(FsmAssertionLowering().run(node) || FsmTaskInliner().run(node)) {
        return 1;
    }
    // §7.2: the rolled bounded loops canonicalize next — after this the
    // walk meets only while and forever, their induced storage arriving
    // as the same pragma markers the inliner uses.
    if(FsmLoopLowering().run(node)) {
        return 1;
    }
    // An inlined task declares its locals after the copy of its arguments.
    if(DeclarationHoisting(true).run(node)) {
        return 1;
    }

    // §3: veriparse_prefix overrides the default; several processes
    // without hints get an ordinal each. Every prefix must be distinct —
    // a hint that collides with another process's hint or ordinal is
    // rejected here, where the clash can be named, not later at the §10
    // declaration check where the message would blame the wrong thing.
    std::vector<std::string> prefixes;
    for(std::size_t i = 0; i < marked.size(); ++i) {
        std::string prefix = (marked.size() > 1) ? ("__fsm" + std::to_string(i)) : "__fsm";
        const auto &prefix_hint = get_pragma(marked[i].first, "veriparse_prefix");
        if(prefix_hint) {
            const auto &expr = prefix_hint->get_expression();
            std::string wanted;
            if(expr && expr->is_node_type(AST::NodeType::StringConst)) {
                wanted = AST::cast_to<AST::StringConst>(expr)->get_value();
            } else if(expr && expr->is_node_type(AST::NodeType::Identifier)) {
                wanted = AST::cast_to<AST::Identifier>(expr)->get_name();
            }
            bool valid =
                !wanted.empty() &&
                (std::isalpha(static_cast<unsigned char>(wanted.front())) || wanted.front() == '_');
            for(const char c : wanted) {
                valid &= std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_';
            }
            if(!valid) {
                LOG_ERROR_N(marked[i].first) << "veriparse_prefix wants an identifier to prefix "
                                             << "the generated declarations with";
                return 1;
            }
            prefix = wanted;
        }
        prefixes.push_back(prefix);
    }
    for(std::size_t i = 0; i < prefixes.size(); ++i) {
        for(std::size_t j = i + 1; j < prefixes.size(); ++j) {
            if(prefixes[i] == prefixes[j]) {
                LOG_ERROR_N(marked[j].first)
                    << "prefix '" << prefixes[j] << "' is already taken by another "
                    << "marked process of this module — hint or ordinal — and the "
                    << "generated declarations need distinct prefixes";
                return 1;
            }
        }
    }
    for(std::size_t i = 0; i < marked.size(); ++i) {
        ret += compile_process(module, node, marked[i].first, marked[i].second, prefixes[i]);
    }

    // A statement that several states run is written in the arm of each of
    // them, with the blocks and the locals it holds: the copies get names
    // of their own (ADR-0030 §3).
    if(!ret && ScopeResolution().run(node)) {
        return 1;
    }

    return ret;
}

int ImplicitFsmElaboration::collect_body(const AST::Node::Ptr &node,
                                         std::vector<AST::EventStatement::Ptr> &waits,
                                         AST::Sens::Ptr &clock, bool &has_wait, TempScope scope)
{
    if(!node) {
        return 0;
    }

    switch(node->get_node_type()) {
    case AST::NodeType::Block: {
        const auto &statements = AST::cast_to<AST::Block>(node)->get_statements();
        if(statements) {
            for(const auto &stmt : *statements) {
                // §6: a declaration met here names a temporary — legal only
                // in a scope no cut point spans, visible to the block's
                // later statements, dead at its end.
                if(stmt->is_node_type(AST::NodeType::Var)) {
                    const auto &var = AST::cast_to<AST::Var>(stmt);
                    if(var->get_init() &&
                       check_impure_calls(AST::to_node(var->get_init()->get_var()))) {
                        return 1;
                    }
                    if(contains_event_statement(node)) {
                        LOG_ERROR_N(stmt)
                            << "temporary '" << var->get_name() << "' is declared in a "
                            << "scope a cut point spans: it would have to outlive the "
                            << "cycle, which '=' cannot mean — a register takes '<=' at "
                            << "module level";
                        return 1;
                    }
                    if(var->get_unpacked_dims() && !var->get_unpacked_dims()->empty()) {
                        LOG_ERROR_N(stmt) << "array temporary '" << var->get_name()
                                          << "': not handled by the lowering yet";
                        return 1;
                    }
                    if(scope.visible.count(var->get_name())) {
                        LOG_ERROR_N(stmt)
                            << "temporary '" << var->get_name() << "' shadows one of an "
                            << "enclosing scope: substitution binds by name — rename it";
                        return 1;
                    }
                    scope.visible.insert(var->get_name());
                    scope.writable.insert(var->get_name());
                    if(!scope.verbatim) {
                        m_proc.temps[var->get_name()] = var;
                    }
                    continue;
                }
                if(collect_body(stmt, waits, clock, has_wait, scope)) {
                    return 1;
                }
            }
        }
        return 0;
    }

    case AST::NodeType::EventStatement: {
        const auto &event = AST::cast_to<AST::EventStatement>(node);
        if(check_wait(event, clock)) {
            return 1;
        }
        m_proc.wait_index[event.get()] = waits.size();
        waits.push_back(event);
        has_wait = true;
        // `@(posedge clk) stmt;` attaches the statement to the wait: it runs
        // after the edge, so it belongs to the following segment.
        return collect_body(event->get_statement(), waits, clock, has_wait, scope);
    }

    case AST::NodeType::NonblockingSubstitution: {
        const auto &nba = AST::cast_to<AST::NonblockingSubstitution>(node);
        // `#d q <= e` and `q <= #d e` park the delay on the assignment
        // itself, not on a DelayStatement.
        if(nba->get_ldelay() || nba->get_rdelay()) {
            LOG_ERROR_N(node) << "'#' delay in a marked process: simulation timing "
                              << "with no hardware meaning";
            return 1;
        }
        // A hierarchical target is a member of one of this module's
        // interface ports, or it writes another scope — no machine of
        // this module can own that register.
        // The target is a signal or a bit, part or element select of one
        // (§6): any other form names no single register to commit.
        {
            const auto &id = nba_base(nba);
            if(!id) {
                LOG_ERROR_N(node) << "'<=' to a target that is neither a signal nor a select "
                                  << "of one (a concatenation?): assign each signal on its own";
                return 1;
            }
            if(id->get_hier() && !hier_is_iface_member(id, m_proc.iface_ports)) {
                LOG_ERROR_N(node) << "'<=' to '" << nba_target(nba) << "': a hierarchical "
                                  << "target must be a member of an interface port of this "
                                  << "module";
                return 1;
            }
        }
        // §6.2: one signal, one discipline — the set makes the check
        // order-independent against the '=' classification.
        m_proc.nba_targets.insert(nba_target(nba));
        if(m_proc.decoded.count(nba_target(nba))) {
            LOG_ERROR_N(node) << "'<=' to '" << nba_target(nba) << "', which already takes "
                              << "'=': a target cannot be a register and a decoded output "
                              << "at once";
            return 1;
        }
        // §6.1 consequence 3: one variable cannot be both a wire and a
        // flop — '<=' to a temporary is a contradiction, not a choice.
        if(scope.visible.count(nba_target(nba))) {
            LOG_ERROR_N(node) << "'<=' to temporary '" << nba_target(nba)
                              << "': it already takes '=' — mixing the two forms on one "
                              << "target contradicts what the variable is";
            return 1;
        }
        // Both sides: the left holds index expressions.
        if(check_impure_calls(AST::to_node(nba->get_left()))) {
            return 1;
        }
        // The value is read where the assignment stands: it may be the time.
        return check_impure_calls(AST::to_node(nba->get_right()), true);
    }

    case AST::NodeType::IfStatement: {
        const auto &ifs = AST::cast_to<AST::IfStatement>(node);
        // §6.1: a write under a branch to an outer temporary would make its
        // value conditional — arms may only write what they declare. A
        // cut-point-free branch stays verbatim, and its own temporaries are
        // ordinary scoped SystemVerilog there, not walked ones.
        TempScope arm_scope = scope;
        arm_scope.writable.clear();
        arm_scope.verbatim =
            scope.verbatim || !(contains_event_statement(node) || contains_jump(node) ||
                                contains_outer_blocking(node) || contains_exit_value(node));
        bool arms_wait = false;
        if(collect_body(ifs->get_true_statement(), waits, clock, arms_wait, arm_scope)) {
            return 1;
        }
        if(collect_body(ifs->get_false_statement(), waits, clock, arms_wait, arm_scope)) {
            return 1;
        }
        // Rejected in condition position wherever it appears: a verbatim
        // branch would carry the call into the always_ff (§9).
        if(check_impure_calls(ifs->get_cond())) {
            return 1;
        }
        if(arms_wait || contains_jump(node) || contains_outer_blocking(node) ||
           contains_exit_value(node)) {
            m_proc.forking.insert(node.get());
        }
        has_wait |= arms_wait;
        return 0;
    }

    case AST::NodeType::CaseStatement: {
        const auto &caselist = AST::cast_to<AST::CaseStatement>(node)->get_caselist();
        TempScope arm_scope = scope;
        arm_scope.writable.clear();
        arm_scope.verbatim =
            scope.verbatim || !(contains_event_statement(node) || contains_jump(node) ||
                                contains_outer_blocking(node) || contains_exit_value(node));
        bool arms_wait = false;
        std::size_t defaults = 0;
        if(caselist) {
            for(const auto &arm : *caselist) {
                const auto &conds = arm->get_cond();
                if(!conds || conds->empty()) {
                    ++defaults;
                }
                if(collect_body(arm->get_statement(), waits, clock, arms_wait, arm_scope)) {
                    return 1;
                }
            }
        }
        // The grammar admits several default arms; IEEE 1800-2017 §12.5
        // allows at most one, and the guard construction has no condition
        // to give a second one.
        if(defaults > 1) {
            LOG_ERROR_N(node) << "case with " << defaults << " default arms in a marked "
                              << "process: at most one (IEEE 1800-2017 §12.5)";
            return 1;
        }
        // A forking case is if-converted with `==`, but item matching is
        // case equality (IEEE 1800-2017 §12.5): an item with x/z bits can
        // never satisfy the guard, so it is rejected, not silently dropped.
        // A cut-point-free case stays verbatim and keeps its semantics.
        const bool forking = arms_wait || contains_jump(node) || contains_outer_blocking(node) ||
                             contains_exit_value(node);
        if(forking && caselist) {
            for(const auto &arm : *caselist) {
                const auto &conds = arm->get_cond();
                if(!conds) {
                    continue;
                }
                for(const auto &value : *conds) {
                    if(!value->is_node_type(AST::NodeType::IntConst)) {
                        continue;
                    }
                    const auto &text = AST::cast_to<AST::IntConst>(value)->get_value();
                    if(text.find_first_of("xXzZ?") != std::string::npos) {
                        LOG_ERROR_N(value) << "case item '" << text << "' with x/z bits in a case "
                                           << "holding cut points: the fork guard uses logical "
                                           << "equality, which such an item never satisfies "
                                           << "(IEEE 1800-2017 §12.5)";
                        return 1;
                    }
                }
            }
        }
        if(check_impure_calls(AST::cast_to<AST::CaseStatement>(node)->get_comp())) {
            return 1;
        }
        if(forking) {
            m_proc.forking.insert(node.get());
        }
        has_wait |= arms_wait;
        return 0;
    }

    case AST::NodeType::CasexStatement:
    case AST::NodeType::CasezStatement:
        LOG_ERROR_N(node) << "casex/casez in a marked process: wildcard matching "
                          << "is not handled by the lowering yet";
        return 1;

    case AST::NodeType::Pragmalist: {
        // (* veriparse_no_unroll *) directly on a loop keeps it rolled
        // (§7.2); any other statement pragma is transparent.
        const auto &pragmalist = AST::cast_to<AST::Pragmalist>(node);
        const bool no_unroll = has_pragma(pragmalist, "veriparse_no_unroll");
        const auto &statements = pragmalist->get_statements();
        if(statements) {
            for(const auto &stmt : *statements) {
                const bool loop = stmt->is_node_type(AST::NodeType::RepeatStatement) ||
                                  stmt->is_node_type(AST::NodeType::ForStatement) ||
                                  stmt->is_node_type(AST::NodeType::WhileStatement);
                if(no_unroll && loop) {
                    if(collect_loop(stmt, true, waits, clock, has_wait)) {
                        return 1;
                    }
                } else if(collect_body(stmt, waits, clock, has_wait, scope)) {
                    return 1;
                }
            }
        }
        return 0;
    }

    case AST::NodeType::WhileStatement:
        return collect_loop(node, false, waits, clock, has_wait);

    case AST::NodeType::RepeatStatement:
    case AST::NodeType::ForStatement:
        return collect_loop(node, false, waits, clock, has_wait);

    case AST::NodeType::ForeverStatement:
        // §2: the perpetual form — the §7.3 back-edge with no exit test.
        return collect_loop(node, false, waits, clock, has_wait);

    case AST::NodeType::Break:
    case AST::NodeType::Continue:
        // §8: a CFG edge — resolved during the path walk, where the
        // innermost enclosing loop is known.
        return 0;

    case AST::NodeType::ParallelBlock:
        LOG_ERROR_N(node) << "fork/join in a marked process: concurrent control "
                          << "flow the state model cannot express (IEEE 1800-2017 §9.3.2)";
        return 1;

    case AST::NodeType::Disable:
        LOG_ERROR_N(node) << "disable in a marked process: abortive control flow "
                          << "the state model cannot express (IEEE 1800-2017 §9.6.2)";
        return 1;

    case AST::NodeType::TaskCall:
    case AST::NodeType::Call:
        LOG_ERROR_N(node) << "statement call to '"
                          << AST::cast_to<AST::Identifier>(node)->get_name()
                          << "': no task by that name in the module — a known task "
                          << "would have been inlined (§7.4) — and a function called "
                          << "as a statement discards its result";
        return 1;

    case AST::NodeType::SingleStatement: {
        const auto &single = AST::cast_to<AST::SingleStatement>(node);
        if(single->get_delay()) {
            LOG_ERROR_N(node) << "'#' delay in a marked process: simulation timing "
                              << "with no hardware meaning";
            return 1;
        }
        return collect_body(single->get_statement(), waits, clock, has_wait, scope);
    }

    case AST::NodeType::BlockingSubstitution: {
        // §6: '=' names a combinational value within one cycle, and the
        // check is scoping — its target is a temporary declared in a
        // scope no cut point spans, written where it is declared.
        const auto &blocking = AST::cast_to<AST::BlockingSubstitution>(node);
        const auto &target = lvalue_target(blocking->get_left());
        if(blocking->get_left() && blocking->get_left()->get_var() &&
           blocking->get_left()->get_var()->is_node_type(AST::NodeType::Identifier) &&
           AST::cast_to<AST::Identifier>(blocking->get_left()->get_var())->get_hier()) {
            const auto &id = AST::cast_to<AST::Identifier>(blocking->get_left()->get_var());
            if(hier_is_iface_member(id, m_proc.iface_ports)) {
                LOG_ERROR_N(node) << "'=' to interface member '" << target << "': a member "
                                  << "of an interface port is a signal of the machine — "
                                  << "commit it with '<='";
            } else {
                LOG_ERROR_N(node) << "'=' to '" << target << "': a hierarchical target "
                                  << "must be a member of an interface port of this module";
            }
            return 1;
        }
        if(blocking->get_ldelay() || blocking->get_rdelay()) {
            LOG_ERROR_N(node) << "'#' delay in a marked process: simulation timing "
                              << "with no hardware meaning";
            return 1;
        }
        if(check_impure_calls(AST::to_node(blocking->get_right()))) {
            return 1;
        }
        if(scope.writable.count(target)) {
            return 0;
        }
        if(target.empty()) {
            LOG_ERROR_N(node) << "'=' target is not a plain identifier: slice writes to "
                              << "a temporary are not handled by the lowering yet";
            return 1;
        }
        if(scope.visible.count(target)) {
            LOG_ERROR_N(node) << "'=' to temporary '" << target << "' under a branch it is not "
                              << "declared in: the value would be conditional, which v1 does not "
                              << "if-convert — declare the temporary inside the branch, or assign "
                              << "it once before it";
            return 1;
        }
        {
            // §6.2: a module-level '=' target is a decoded output.
            bool is_input = false;
            bool is_port = false;
            const auto &mdecl = find_declaration(m_proc.module, target, &is_input, &is_port);
            if(mdecl) {
                if(is_input) {
                    LOG_ERROR_N(node) << "'=' to input port '" << target
                                      << "': no process may drive it (IEEE §9.2.2.4)";
                    return 1;
                }
                // A decoded output is a variable the emitted always_comb
                // drives. Before DefaultResolution an ANSI `output logic`
                // is still an ImplicitNet carrying its data type, and
                // §23.2.2.3 makes that port a variable; an explicit net
                // keyword is a net whatever data type it carries, and a
                // name that declares no signal at all — a parameter, a
                // typedef — has nothing to drive.
                const auto &as_net = std::dynamic_pointer_cast<AST::Net>(mdecl);
                const bool port_variable =
                    is_port && mdecl->is_node_type(AST::NodeType::ImplicitNet) && as_net &&
                    as_net->get_type() &&
                    !as_net->get_type()->is_node_type(AST::NodeType::ImplicitType);
                if(as_net && !port_variable) {
                    LOG_ERROR_N(node)
                        << "'=' to '" << target << "', which is a net: a decoded output "
                        << "is a variable the emitted always_comb drives (IEEE 1800-2017 "
                           "§23.2.2.3)";
                    return 1;
                }
                if(!as_net && !std::dynamic_pointer_cast<AST::Var>(mdecl)) {
                    LOG_ERROR_N(node)
                        << "'=' to '" << target << "', which is not a variable: nothing "
                        << "for a decoded output to drive";
                    return 1;
                }
                if(m_proc.nba_targets.count(target)) {
                    LOG_ERROR_N(node)
                        << "'=' to '" << target << "', which already takes '<=': a target "
                        << "cannot be a register and a decoded output at once";
                    return 1;
                }
                m_proc.decoded[target] = AST::to_node(mdecl);
                return 0;
            }
        }
        LOG_ERROR_N(node) << "'=' to '" << target << "', which is not a scope-local "
                          << "temporary: a value that must survive the edge takes '<=', "
                          << "a temporary is declared in a scope without a cut point";
        return 1;
    }

    case AST::NodeType::DelayStatement:
        LOG_ERROR_N(node) << "'#' delay in a marked process: simulation timing "
                          << "with no hardware meaning";
        return 1;

    case AST::NodeType::SystemCall:
        // §6.5: copied into the state that runs it. The arguments are read
        // once, where the call stands: any system function may be there.
        if(is_system_task(node)) {
            return 0;
        }
        LOG_ERROR_N(node) << "system task '$" << AST::cast_to<AST::SystemCall>(node)->get_syscall()
                          << "' in a marked process: only the tasks that print or end the "
                          << "simulation are copied, one that writes a signal or reads its "
                          << "arguments later is not";
        return 1;

    case AST::NodeType::ImmediateAssert:
    case AST::NodeType::ImmediateAssume:
    case AST::NodeType::ImmediateCover: {
        // §6.5: copied whole into the state that runs it, so its actions
        // hold what a branch kept verbatim may hold.
        if(contains_event_statement(node) || contains_jump(node) || contains_outer_blocking(node) ||
           contains_induced(node) || contains_commit(node)) {
            // FsmAssertionLowering makes an 'if' of the others.
            LOG_ERROR_N(node) << "an assertion whose action holds a wait, a jump, a '=', a "
                              << "'<=' or a task with arguments, and that is deferred or "
                              << "stands in a task that an unmarked process calls too: write "
                              << "the action in an 'if' beside the assertion";
            return 1;
        }
        const auto &assertion = AST::cast_to<AST::ImmediateAssertion>(node);
        TempScope action_scope = scope;
        action_scope.writable.clear();
        action_scope.verbatim = true;
        return collect_body(assertion->get_pass_statement(), waits, clock, has_wait,
                            action_scope) ||
               collect_body(assertion->get_fail_statement(), waits, clock, has_wait, action_scope);
    }

    case AST::NodeType::WaitStatement:
        LOG_ERROR_N(node) << "level-sensitive wait in a marked process: not an "
                          << "edge, no boundary to cut at";
        return 1;

    default:
        LOG_ERROR_N(node) << "construct not handled by the FSM lowering: " << node->get_node_type();
        return 1;
    }
}

int ImplicitFsmElaboration::collect_loop(const AST::Node::Ptr &node, bool kept_rolled,
                                         std::vector<AST::EventStatement::Ptr> &waits,
                                         AST::Sens::Ptr &clock, bool &has_wait)
{
    LoopInfo info;
    switch(node->get_node_type()) {
    case AST::NodeType::WhileStatement: {
        const auto &loop = AST::cast_to<AST::WhileStatement>(node);
        info.kind = LoopInfo::Kind::WHILE;
        info.cond = loop->get_cond();
        info.body = loop->get_statement();
        break;
    }
    case AST::NodeType::ForeverStatement: {
        info.kind = LoopInfo::Kind::FOREVER;
        info.body = AST::cast_to<AST::ForeverStatement>(node)->get_statement();
        break;
    }
    case AST::NodeType::RepeatStatement:
    case AST::NodeType::ForStatement:
        // FsmLoopLowering canonicalizes every rolled bounded loop before
        // the walk; one arriving here means it did not run.
        LOG_ERROR_N(node) << "rolled bounded loop reached the walk without lowering — "
                          << "please report this input";
        return 1;
    default:
        return 1;
    }

    // Loop conditions must read stably in their segment.
    if(check_impure_calls(info.cond)) {
        return 1;
    }

    bool body_wait = false;
    if(collect_body(info.body, waits, clock, body_wait, TempScope{})) {
        return 1;
    }

    if(!body_wait) {
        if(kept_rolled) {
            LOG_ERROR_N(node) << "(* veriparse_no_unroll *) on a loop without a cut point: "
                              << "the loop runs in zero time and there is no state to save — "
                              << "drop the hint and let it unroll";
        } else {
            LOG_ERROR_N(node) << "loop with no cut point survived to the FSM lowering: no "
                              << "static exit, or the unroller refused it — a zero-delay "
                              << "loop has no hardware meaning (IEEE 1800-2017 §9.2.2.1)";
        }
        return 1;
    }

    m_proc.loops[node.get()] = info;
    has_wait = true;
    return 0;
}

void ImplicitFsmElaboration::push_frame(std::vector<Frame> &frames, const AST::Node::Ptr &node,
                                        const AST::Node *loop)
{
    if(!node) {
        return;
    }
    if(node->is_node_type(AST::NodeType::Block)) {
        const auto &block = AST::cast_to<AST::Block>(node);
        const auto &stmts = block->get_statements();
        if(stmts) {
            std::vector<AST::Var::Ptr> decls;
            for(const auto &stmt : *stmts) {
                if(stmt->is_node_type(AST::NodeType::Var)) {
                    decls.push_back(AST::cast_to<AST::Var>(stmt));
                }
            }
            frames.push_back(Frame{stmts, stmts->begin(), loop, block->get_scope(), decls});
        }
        return;
    }
    if(node->is_node_type(AST::NodeType::Pragmalist)) {
        const auto &stmts = AST::cast_to<AST::Pragmalist>(node)->get_statements();
        if(stmts) {
            frames.push_back(Frame{stmts, stmts->begin(), loop, "", {}});
        }
        return;
    }
    auto single = std::make_shared<AST::Node::List>();
    single->push_back(node);
    frames.push_back(Frame{single, single->begin(), loop, "", {}});
}

/// The §10.1 label composition in force at a walk position: the frames'
/// labels joined outward-in.
std::string ImplicitFsmElaboration::labels_of(const std::vector<Frame> &frames)
{
    std::string stem;
    for(const auto &frame : frames) {
        if(frame.label.empty()) {
            continue;
        }
        stem += stem.empty() ? frame.label : "_" + frame.label;
    }
    return stem;
}

int ImplicitFsmElaboration::walk_paths(std::size_t from, const AST::Node::Ptr &guard,
                                       AST::Node::ListPtr action, std::vector<Frame> frames,
                                       Env env, std::set<const AST::Node *> lapped,
                                       std::vector<State> &states, std::vector<Transition> &entry)
{
    const auto record = [&](std::size_t next) -> int {
        if(next >= states.size()) {
            m_proc.hold_needed = true;
        }
        // §6.2 totality: every path assigns every decoded output — a skip
        // is where the source holds and the emitted comb tracks.
        std::map<std::string, AST::Node::Ptr> decode;
        for(const auto &elt : m_proc.decoded) {
            const auto &it = env.find(decode_value_key(elt.first));
            if(it == env.end()) {
                LOG_ERROR_N(elt.second)
                    << "decoded output '" << elt.first << "' is not assigned on a path "
                    << (from == k_entry
                            ? std::string("of the init segment")
                            : "leaving the state at line " +
                                  std::to_string(states[from].cut_points.front().wait->get_line()))
                    << ": every path between two cut points assigns every decoded "
                    << "output";
                return 1;
            }
            decode[elt.first] = it->second;
        }
        if(from == k_entry) {
            entry.push_back(Transition{guard, action, next, decode});
            if(entry.size() > k_max_state_paths) {
                LOG_ERROR_N(m_proc.process)
                    << "more than " << k_max_state_paths << " paths before the first wait: "
                    << "the reset branch cannot fork";
                return 1;
            }
        } else {
            states[from].out.push_back(Transition{guard, action, next, decode});
            if(states[from].out.size() > k_max_state_paths) {
                LOG_ERROR_N(states[from].cut_points.front().wait)
                    << "more than " << k_max_state_paths << " paths leave the state at this "
                    << "wait: the branches of one cycle that hold a jump or decide a value "
                    << "read later multiply. A cut point between them splits the cycle";
                return 1;
            }
        }
        return 0;
    };

    while(!frames.empty()) {
        Frame &top = frames.back();
        if(top.it == top.stmts->end()) {
            // §6: a block's temporaries die at its end — the scope is the
            // lifetime, and a read past it must not substitute.
            for(const auto &decl : top.decls) {
                env.erase(decl->get_name());
            }
            // The end of a loop's body is its back-edge (§7.3): fork at the
            // loop head again instead of popping through.
            if(top.loop) {
                const AST::Node *loop = top.loop;
                frames.pop_back();
                return loop_fork(loop, false, from, guard, action, frames, env, lapped, states,
                                 entry);
            }
            frames.pop_back();
            continue;
        }
        const AST::Node::Ptr stmt = *top.it;
        ++top.it;

        const std::string &fn = stmt->get_filename();
        const int ln = stmt->get_line();

        switch(stmt->get_node_type()) {
        case AST::NodeType::Block: {
            const auto &label = AST::cast_to<AST::Block>(stmt)->get_scope();
            if(!label.empty() && !contains_event_statement(stmt)) {
                if(from == k_entry) {
                    // §10.1: the init segment is not a state — a label whose
                    // block holds no cut point has nothing to point at. One
                    // that does names its states through the stack instead.
                    LOG_WARNING_N(stmt)
                        << "label '" << label << "' names the init segment: the reset "
                        << "branch is not a state, so the name is dropped";
                } else if(guard) {
                    // Under a fork guard the block does not delimit the
                    // state alone: naming it after one arm would be wrong on
                    // the paths that take the other (§10.1).
                    LOG_WARNING_N(stmt)
                        << "label '" << label << "' sits under a fork condition: it does "
                        << "not delimit a state alone, so the name is dropped";
                } else if(states[from].cut_points.front().stem.empty()) {
                    // A cut-point-free labelled block is one state's action:
                    // the state it belongs to takes the name (§10.1).
                    const auto &outer = labels_of(frames);
                    states[from].cut_points.front().stem =
                        outer.empty() ? label : outer + "_" + label;
                }
            }
            push_frame(frames, stmt);
            break;
        }

        case AST::NodeType::Pragmalist:
            push_frame(frames, stmt);
            break;

        case AST::NodeType::SingleStatement:
            // Validated delay-free by the collector; the wrapper is
            // transparent, but around a system task, whose `;` it holds.
            if(is_system_task(stmt)) {
                const auto &placed = clone_subst(stmt, env);
                if(check_temp_reads(placed, env)) {
                    return 1;
                }
                action->push_back(placed);
                break;
            }
            push_frame(frames, AST::cast_to<AST::SingleStatement>(stmt)->get_statement());
            break;

        case AST::NodeType::Var: {
            // §6: a temporary's declaration — its frame carries the scope,
            // the environment carries the value, and an initializer is the
            // first assignment.
            const auto &var = AST::cast_to<AST::Var>(stmt);
            if(var->get_init() && var->get_init()->get_var()) {
                if(process_blocking(var, var->get_name(), AST::to_node(var->get_init()->get_var()),
                                    env, fn, ln)) {
                    return 1;
                }
            }
            break;
        }

        case AST::NodeType::BlockingSubstitution: {
            // §6.1: substitution, not rewriting — the value dissolves into
            // its readers through the environment (process_blocking).
            const auto &blocking = AST::cast_to<AST::BlockingSubstitution>(stmt);
            const auto &target = lvalue_target(blocking->get_left());
            if(m_proc.decoded.count(target)) {
                // §6.2: a decoded output's segment value, held twice. The
                // path's end snapshots it as written for the arrival value:
                // the comb assigns it to the output, which converts it. A
                // later reader of the segment takes it as the output holds
                // it, at the declared width and sign (§6.1).
                const auto &value =
                    clone_subst(AST::to_node(blocking->get_right()->get_var()), env);
                if(check_temp_reads(value, env)) {
                    return 1;
                }
                env[decode_value_key(target)] = value;
                env[target] = as_held_by(target, value);
                break;
            }
            const auto &decl = find_temp_decl(frames, target);
            if(!decl) {
                LOG_ERROR_N(stmt) << "'=' to '" << target << "' with no declaration in "
                                  << "scope: the collector should have refused this — "
                                  << "please report this input";
                return 1;
            }
            if(process_blocking(decl, target, AST::to_node(blocking->get_right()->get_var()), env,
                                fn, ln)) {
                return 1;
            }
            break;
        }

        case AST::NodeType::NonblockingSubstitution: {
            // §7.4: a copy-in capture — and a copy-out, whose measured
            // §13.3 visibility is immediate — is an induced commit that
            // forward-substitutes within its own segment (§6.1): a reader
            // before the first cut sees the value, later segments the
            // register.
            if(m_inline.captures.count(stmt.get()) || m_inline.copyouts.count(stmt.get())) {
                const auto &nba = AST::cast_to<AST::NonblockingSubstitution>(stmt);
                const auto &value = clone_subst(AST::to_node(nba->get_right()->get_var()), env);
                if(check_temp_reads(value, env)) {
                    return 1;
                }
                push_induced(action, nba, value, fn, ln);
                env[nba_target(nba)] =
                    m_inline.counts.count(stmt.get()) ? value : as_held_by(nba_target(nba), value);
                break;
            }
            const auto &placed = env.empty() ? stmt : subst_into(stmt->clone(), env);
            if(check_temp_reads(placed, env)) {
                return 1;
            }
            // A user commit supersedes an induced capture to the same
            // target in this segment: the capture's value already reached
            // its readers through the environment, and storage takes the
            // last write, as in the source (§6.1, §7.4).
            {
                const std::string &target =
                    nba_target(AST::cast_to<AST::NonblockingSubstitution>(placed));
                for(auto it = action->begin(); it != action->end();) {
                    // A select supersedes nothing: it leaves the other bits
                    // of the capture standing.
                    const bool induced =
                        !nba_is_select(AST::cast_to<AST::NonblockingSubstitution>(placed)) &&
                        m_proc.induced.count(it->get()) &&
                        (*it)->is_node_type(AST::NodeType::NonblockingSubstitution) &&
                        nba_target(AST::cast_to<AST::NonblockingSubstitution>(*it)) == target;
                    it = induced ? action->erase(it) : std::next(it);
                }
            }
            action->push_back(placed);
            break;
        }

        case AST::NodeType::IfStatement: {
            // Cut-point-free: a plain conditional inside the action, no
            // state spent on it (§4). One holding an inlined call carries
            // its induced commits through the branch-local environment.
            if(!m_proc.forking.count(stmt.get())) {
                if(contains_induced(stmt)) {
                    std::set<std::string> committed;
                    Env env_branch = env;
                    const auto &placed = emit_verbatim(stmt, env_branch, committed);
                    if(!placed) {
                        return 1;
                    }
                    for(const auto &target : committed) {
                        env[target] = nullptr; // branch-dependent past the if
                    }
                    action->push_back(placed);
                    break;
                }
                const auto &placed = env.empty() ? stmt : subst_into(stmt->clone(), env);
                if(check_temp_reads(placed, env)) {
                    return 1;
                }
                action->push_back(placed);
                break;
            }
            const auto &ifs = AST::cast_to<AST::IfStatement>(stmt);
            {
                bool dead = false;
                const auto &cond_subst = clone_subst(ifs->get_cond(), env);
                if(check_temp_reads(cond_subst, env)) {
                    return 1;
                }
                const auto &leg_guard = conjoin(guard, cond_subst, fn, ln, &dead);
                if(!dead) {
                    warn_fork_arm_label(ifs->get_true_statement());
                    std::vector<Frame> leg = frames;
                    push_frame(leg, ifs->get_true_statement());
                    if(walk_paths(from, leg_guard, copy_list(action), leg, env, lapped, states,
                                  entry)) {
                        return 1;
                    }
                }
            }
            {
                // A missing else is the fall-through path: the machine takes
                // it in zero extra statements, not zero probability.
                bool dead = false;
                const auto &leg_guard = conjoin(
                    guard, make_ulnot(clone_subst(ifs->get_cond(), env), fn, ln), fn, ln, &dead);
                if(!dead) {
                    warn_fork_arm_label(ifs->get_false_statement());
                    std::vector<Frame> leg = frames;
                    push_frame(leg, ifs->get_false_statement());
                    if(walk_paths(from, leg_guard, copy_list(action), leg, env, lapped, states,
                                  entry)) {
                        return 1;
                    }
                }
            }
            return 0;
        }

        case AST::NodeType::CaseStatement: {
            if(!m_proc.forking.count(stmt.get())) {
                if(contains_induced(stmt)) {
                    std::set<std::string> committed;
                    Env env_branch = env;
                    const auto &placed = emit_verbatim(stmt, env_branch, committed);
                    if(!placed) {
                        return 1;
                    }
                    for(const auto &target : committed) {
                        env[target] = nullptr; // arm-dependent past the case
                    }
                    action->push_back(placed);
                    break;
                }
                const auto &placed = env.empty() ? stmt : subst_into(stmt->clone(), env);
                if(check_temp_reads(placed, env)) {
                    return 1;
                }
                action->push_back(placed);
                break;
            }
            const auto &cs = AST::cast_to<AST::CaseStatement>(stmt);
            // One leg per arm, guarded by the disjunction of its matches;
            // the default arm — or the fall-through when there is none —
            // takes the conjunction of every match negated.
            std::vector<std::pair<AST::Node::Ptr, AST::Node::Ptr>> legs;
            AST::Node::Ptr not_any;
            bool has_default = false;
            const auto &caselist = cs->get_caselist();
            if(caselist) {
                for(const auto &arm : *caselist) {
                    const auto &conds = arm->get_cond();
                    if(!conds || conds->empty()) {
                        has_default = true;
                        legs.emplace_back(nullptr, arm->get_statement());
                        continue;
                    }
                    AST::Node::Ptr match;
                    for(const auto &value : *conds) {
                        const auto &comp_subst = clone_subst(cs->get_comp(), env);
                        if(check_temp_reads(comp_subst, env)) {
                            return 1;
                        }
                        const auto &eq = make_eq(comp_subst, value->clone(), fn, ln);
                        match = match ? make_lor(match, eq, fn, ln) : eq;
                    }
                    legs.emplace_back(match, arm->get_statement());
                    not_any = conjoin(not_any, make_ulnot(match->clone(), fn, ln), fn, ln);
                }
            }
            for(auto &leg : legs) {
                if(!leg.first) {
                    leg.first = not_any;
                }
            }
            for(const auto &leg : legs) {
                bool dead = false;
                const auto &leg_guard = conjoin(guard, leg.first, fn, ln, &dead);
                if(dead) {
                    continue;
                }
                warn_fork_arm_label(leg.second);
                std::vector<Frame> lf = frames;
                push_frame(lf, leg.second);
                if(walk_paths(from, leg_guard, copy_list(action), lf, env, lapped, states, entry)) {
                    return 1;
                }
            }
            if(!has_default) {
                bool dead = false;
                const auto &leg_guard = conjoin(guard, not_any, fn, ln, &dead);
                if(!dead) {
                    std::vector<Frame> lf = frames;
                    if(walk_paths(from, leg_guard, copy_list(action), lf, env, lapped, states,
                                  entry)) {
                        return 1;
                    }
                }
            }
            return 0;
        }

        case AST::NodeType::ImmediateAssert:
        case AST::NodeType::ImmediateAssume:
        case AST::NodeType::ImmediateCover: {
            const auto &placed = clone_subst(stmt, env);
            if(check_temp_reads(placed, env)) {
                return 1;
            }
            action->push_back(placed);
            break;
        }

        case AST::NodeType::WhileStatement:
        case AST::NodeType::RepeatStatement:
        case AST::NodeType::ForStatement:
        case AST::NodeType::ForeverStatement:
            // A loop the CFG keeps, registered by the collector: fork at
            // its head (§2, §7.2, §7.3).
            return loop_fork(stmt.get(), true, from, guard, action, frames, env, lapped, states,
                             entry);

        case AST::NodeType::Break:
        case AST::NodeType::Continue: {
            // §8: a jump is just an edge. Unwind to the innermost loop the
            // CFG sees: continue takes its back-edge — the step and the
            // test — break continues past it, skipping both.
            std::size_t depth = frames.size();
            while(depth > 0 && !frames[depth - 1].loop) {
                --depth;
            }
            if(depth == 0) {
                LOG_ERROR_N(stmt) << "break/continue outside a loop the CFG sees: nothing "
                                  << "to jump within";
                return 1;
            }
            const AST::Node *loop = frames[depth - 1].loop;
            std::vector<Frame> unwound(frames.begin(), frames.begin() + (depth - 1));
            if(stmt->is_node_type(AST::NodeType::Continue)) {
                return loop_fork(loop, false, from, guard, action, unwound, env, lapped, states,
                                 entry);
            }
            return walk_paths(from, guard, action, unwound, env, lapped, states, entry);
        }

        case AST::NodeType::EventStatement: {
            const auto &event = AST::cast_to<AST::EventStatement>(stmt);
            const std::size_t idx = m_proc.wait_index.at(event.get());
            // §10.1: the labels in force name the state cut here.
            if(states[idx].cut_points.front().stem.empty()) {
                states[idx].cut_points.front().stem = labels_of(frames);
            }
            if(record(idx)) {
                return 1;
            }
            // Every path reaches a given wait with the same continuation —
            // its syntactic position fixes it — so its outgoing paths are
            // walked once, on first arrival. The environment and the lap
            // set die with the segment: the next one reads committed
            // registers.
            if(!m_proc.walked.insert(idx).second) {
                return 0;
            }
            std::vector<Frame> cont = frames;
            push_frame(cont, event->get_statement());
            return walk_paths(idx, nullptr, std::make_shared<AST::Node::List>(), cont, Env{}, {},
                              states, entry);
        }

        default:
            LOG_ERROR_N(stmt) << "construct not handled by the FSM lowering: "
                              << stmt->get_node_type();
            return 1;
        }
    }

    // The process ends: a one-shot parks in the hold state (§2).
    return record(states.size());
}

AST::Var::Ptr ImplicitFsmElaboration::find_temp_decl(const std::vector<Frame> &frames,
                                                     const std::string &name)
{
    for(auto it = frames.rbegin(); it != frames.rend(); ++it) {
        for(const auto &decl : it->decls) {
            if(decl->get_name() == name) {
                return decl;
            }
        }
    }
    return nullptr;
}

int ImplicitFsmElaboration::process_blocking(const AST::Var::Ptr &decl, const std::string &target,
                                             const AST::Node::Ptr &rhs, Env &env,
                                             const std::string &fn, int ln)
{
    AST::Node::Ptr value = clone_subst(rhs, env);
    if(check_temp_reads(value, env)) {
        return 1;
    }
    // A real has no width for a wire to have: its value is a constant,
    // which stands where the temporary is read.
    know_reals();
    if(ParamValue::is_real(decl->get_type())) {
        const AST::Node::Ptr constant =
            ParamValue::as_real(ExpressionEvaluation(m_proc.functions).evaluate_node(value));
        if(!constant || !constant->is_node_type(AST::NodeType::FloatConst)) {
            LOG_ERROR_FL(fn, ln)
                << "'" << target
                << "' is a real assigned a value that is not constant: there is no hardware "
                << "for a real computed at run time";
            return 1;
        }
        env[target] = constant;
        return 0;
    }
    // In any other temporary, a real constant is rounded (IEEE §6.12.1).
    const AST::Node::Ptr real = ExpressionEvaluation(m_proc.functions).evaluate_node(value);
    if(real && real->is_node_type(AST::NodeType::FloatConst)) {
        value = ParamValue::as_integral(real);
    }
    // §6.1: a constant folds inline, truncated to the declared width at
    // substitution time — the one value that never earns a wire. Signed
    // temporaries and widths past 32 keep the wire, whose typed
    // declaration says the same thing without arithmetic here.
    unsigned int width = 0;
    mpz_class folded;
    const bool has_signing =
        decl->get_type() && decl->get_type()->get_signing() != AST::DataType::SigningEnum::NONE;
    const bool atom_signed =
        decl->get_type() && (decl->get_type()->is_node_type(AST::NodeType::IntType) ||
                             decl->get_type()->is_node_type(AST::NodeType::IntegerType) ||
                             decl->get_type()->is_node_type(AST::NodeType::ByteType) ||
                             decl->get_type()->is_node_type(AST::NodeType::ShortintType) ||
                             decl->get_type()->is_node_type(AST::NodeType::LongintType));
    const bool is_signed = (decl->get_type() && decl->get_type()->get_signing() ==
                                                    AST::DataType::SigningEnum::SIGNED) ||
                           (atom_signed && !has_signing);
    if(!is_signed && !declared_width(decl, width) && width >= 1 && width <= 32 &&
       ExpressionEvaluation().evaluate_integer(value, folded)) {
        const mpz_class modulus = mpz_class(1) << width;
        const mpz_class masked = ((folded % modulus) + modulus) % modulus;
        env[target] = AST::to_node(
            make_const(masked.convert_to<unsigned int>(), static_cast<int>(width), fn, ln));
        return 0;
    }
    env[target] = AST::to_node(make_id(materialize_temp(decl, target, value), fn, ln));
    return 0;
}

std::string ImplicitFsmElaboration::materialize_temp(const AST::Var::Ptr &decl,
                                                     const std::string &temp,
                                                     const AST::Node::Ptr &value)
{
    // §6.1: identical expressions share one wire — naming, not binding —
    // but only under the SAME declared type: the type is the truncation.
    for(const auto &wire : m_proc.wires) {
        const bool same_type = (!wire.temp->get_type() && !decl->get_type()) ||
                               (wire.temp->get_type() && decl->get_type() &&
                                wire.temp->get_type()->is_equal(decl->get_type(), false));
        if(same_type && wire.value->is_equal(value, false)) {
            return wire.name;
        }
    }
    const std::string base = m_proc.prefix + "_t_" + temp;
    std::string name = base;
    std::size_t ordinal = 0;
    for(bool taken = true; taken;) {
        taken = false;
        for(const auto &wire : m_proc.wires) {
            if(wire.name == name) {
                name = base + "_" + std::to_string(++ordinal);
                taken = true;
                break;
            }
        }
    }
    m_proc.wires.push_back(MaterializedWire{name, value, decl});
    return name;
}

int ImplicitFsmElaboration::check_temp_reads(const AST::Node::Ptr &node, const Env &env)
{
    if(m_proc.temps.empty() && env.empty()) {
        return 0;
    }
    std::set<std::string> reads;
    switch(node->get_node_type()) {
    case AST::NodeType::Block:
    case AST::NodeType::NonblockingSubstitution:
    case AST::NodeType::IfStatement:
    case AST::NodeType::CaseStatement:
    case AST::NodeType::CasexStatement:
    case AST::NodeType::CasezStatement:
    case AST::NodeType::ImmediateAssert:
    case AST::NodeType::ImmediateAssume:
    case AST::NodeType::ImmediateCover:
        // Statement position: assignment targets are writes, not reads.
        collect_reads(node, reads);
        break;
    default:
        collect_identifier_names(node, reads);
        break;
    }
    for(const auto &read : reads) {
        const auto &found = env.find(read);
        if(found != env.end() && !found->second) {
            LOG_ERROR_N(node) << "'" << read << "' is read in the cycle of a conditional "
                              << "task call that assigns it: the copied value depends on the "
                              << "branch — read it after the next wait, or hoist the call out "
                              << "of the branch";
            return 1;
        }
        if(m_proc.temps.count(read) && !env.count(read)) {
            LOG_ERROR_N(node) << "temporary '" << read << "' is read before it is "
                              << "assigned in this segment — or outside the scope that "
                              << "declares it";
            return 1;
        }
    }
    return 0;
}

/// The value a module-level target holds once assigned, for the readers
/// it is substituted into (§6.1): the assignment converts to the
/// target's declared width and sign (IEEE 1800-2017 §10.7), and a reader
/// must see that, not the source expression's own. A target whose
/// declaration is not in this module — an interface member — or gives no
/// width keeps the value as written.
AST::Node::Ptr ImplicitFsmElaboration::as_held_by(const std::string &target,
                                                  const AST::Node::Ptr &value)
{
    const auto type_of = [this](const std::string &name, std::uint64_t &width, bool &is_signed) {
        AST::Declaration::Ptr decl;
        for(const auto &wire : m_proc.wires) {
            if(wire.name == name) {
                decl = wire.temp;
            }
        }
        if(!decl) {
            decl = find_declaration(m_proc.module, name);
        }
        if(!decl || !decl->get_type() ||
           (decl->get_unpacked_dims() && !decl->get_unpacked_dims()->empty())) {
            return false;
        }
        // A parameter declared with no type, or with a range or a signing
        // alone, takes all or part of its type from its value (§6.20.2),
        // which is not read here.
        if(decl->is_node_category(AST::NodeType::Param) &&
           decl->get_type()->is_node_type(AST::NodeType::ImplicitType)) {
            return false;
        }
        return UnbasedUnsized::type_width(decl->get_type(), width, is_signed);
    };
    // An assignment pattern takes its shape from the target it is assigned
    // to (IEEE 1800-2017 §10.9) and may stand under no cast of a width: a
    // wire of the target's type gives it that context, and the readers
    // take the wire.
    if(value->is_node_type(AST::NodeType::AssignmentPattern)) {
        const auto &decl = find_declaration(m_proc.module, target);
        if(!decl || !decl->get_type() ||
           (decl->get_unpacked_dims() && !decl->get_unpacked_dims()->empty())) {
            return value;
        }
        // The wire is typed by a variable of the target's type, whatever
        // the target is declared as — a port still carries a net here.
        auto typed = std::make_shared<AST::Var>(value->get_filename(), value->get_line());
        typed->set_name(target);
        typed->set_type(AST::cast_to<AST::DataType>(decl->get_type()->clone()));
        return AST::to_node(make_id(materialize_temp(typed, target, value), value->get_filename(),
                                    value->get_line()));
    }
    std::uint64_t width = 0;
    bool is_signed = false;
    if(!type_of(target, width, is_signed) || width == 0 || width > INT32_MAX) {
        return value;
    }
    // A reader takes the value under a size cast, which does not convert a
    // real (IEEE 1800-2017 §6.24.1): a real constant is rounded, and a real
    // computed at run time has no hardware.
    know_reals();
    if(ParamValue::is_real_expression(value, m_proc.real_names, m_proc.functions)) {
        const AST::Node::Ptr rounded =
            ParamValue::as_integral(ExpressionEvaluation(m_proc.functions).evaluate_node(value));
        if(!rounded || !rounded->is_node_type(AST::NodeType::IntConstN)) {
            LOG_ERROR_N(value) << "'" << target
                               << "' is assigned a real computed at run time in a marked "
                                  "process, which a later read takes at its width: a size cast "
                                  "does not convert a real (IEEE 1800-2017 §6.24.1)";
            throw IllegalExpression("a real computed at run time is held by a register");
        }
        return converted_to(rounded, width, is_signed, type_of);
    }
    return converted_to(value, width, is_signed, type_of);
}

void ImplicitFsmElaboration::know_reals()
{
    if(!m_proc.reals_known) {
        m_proc.real_names = ParamValue::real_names(m_proc.module);
        Analysis::Module::get_function_dictionary(m_proc.module, m_proc.functions);
        m_proc.reals_known = true;
    }
}

void ImplicitFsmElaboration::push_induced(const AST::Node::ListPtr &action,
                                          const AST::NonblockingSubstitution::Ptr &src,
                                          const AST::Node::Ptr &rhs, const std::string &fn, int ln)
{
    const std::string target = nba_target(src);
    for(auto it = action->begin(); it != action->end();) {
        const bool induced = m_proc.induced.count(it->get()) &&
                             (*it)->is_node_type(AST::NodeType::NonblockingSubstitution) &&
                             nba_target(AST::cast_to<AST::NonblockingSubstitution>(*it)) == target;
        it = induced ? action->erase(it) : std::next(it);
    }
    // A value the environment made constant folds to the register's width
    // — the coalesced `count - 1` of a lowered repeat's entry, a capture
    // superseded by an arithmetic body write — rather than riding as an
    // expression the RTL reader must fold by eye.
    AST::Node::Ptr value = rhs;
    if(!value->is_node_category(AST::NodeType::Constant)) {
        mpz_class folded;
        unsigned int width = 0;
        const auto &decl = find_declaration(m_proc.module, target);
        if(decl && !declared_width(decl, width) && width >= 1 && width <= 32 &&
           ExpressionEvaluation().evaluate_integer(value, folded) && folded >= 0) {
            const mpz_class modulus = mpz_class(1) << width;
            const mpz_class masked = folded % modulus;
            value = AST::to_node(
                make_const(masked.convert_to<unsigned int>(), static_cast<int>(width), fn, ln));
        }
    }
    const auto &commit = AST::to_node(commit_like(src, value, fn, ln));
    m_proc.induced.insert(commit.get());
    action->push_back(commit);
}

int ImplicitFsmElaboration::loop_fork(const AST::Node *loop, bool entering, std::size_t from,
                                      const AST::Node::Ptr &guard, const AST::Node::ListPtr &action,
                                      const std::vector<Frame> &frames, const Env &env,
                                      const std::set<const AST::Node *> &lapped,
                                      std::vector<State> &states, std::vector<Transition> &entry)
{
    const auto &info = m_proc.loops.at(loop);
    const auto &anchor = info.cond ? info.cond : info.body;
    const std::string &fn = anchor->get_filename();
    const int ln = anchor->get_line();

    // Entering the body: a lap that reached this head again without
    // crossing a cut point re-enters in zero time (IEEE §9.2.2.1, §9).
    const auto enter_body = [&](const AST::Node::Ptr &leg_guard, AST::Node::ListPtr leg_action,
                                Env leg_env) -> int {
        if(lapped.count(loop)) {
            LOG_ERROR_N(anchor) << "a path through this loop's body reaches the loop head again "
                                << "without crossing a cut point: a zero-delay lap "
                                << "(IEEE 1800-2017 §9.2.2.1). If a rolled "
                                << "repeat with a possibly-zero count sits on that path, "
                                << "its skip is the lap: a cut point after it breaks it";
            return 1;
        }
        auto leg_lapped = lapped;
        leg_lapped.insert(loop);
        auto leg_frames = frames;
        push_frame(leg_frames, info.body, loop);
        return walk_paths(from, leg_guard, leg_action, leg_frames, leg_env, leg_lapped, states,
                          entry);
    };
    const auto skip_past = [&](const AST::Node::Ptr &leg_guard, AST::Node::ListPtr leg_action,
                               Env leg_env) -> int {
        return walk_paths(from, leg_guard, leg_action, frames, leg_env, lapped, states, entry);
    };

    switch(info.kind) {
    case LoopInfo::Kind::WHILE: {
        // A constant test folds at the head: while (1) is the perpetual
        // form spelled differently (§2) — no dead exit leg, no hold state
        // it would otherwise force — and while (0) never runs. The fold
        // reads through the environment, so a lowered repeat's known
        // count folds its entry test away like today's direct form.
        bool value = false;
        if(ExpressionEvaluation().evaluate_truth(clone_subst(info.cond, env), value)) {
            if(!value) {
                return skip_past(guard, copy_list(action), env);
            }
            return enter_body(guard, action, env);
        }
        // §7.3: the test re-evaluates at the head, entry and back-edge
        // alike, over the segment's values.
        {
            bool dead = false;
            const auto &cond_subst = clone_subst(info.cond, env);
            if(check_temp_reads(cond_subst, env)) {
                return 1;
            }
            const auto &leg_guard = conjoin(guard, cond_subst, fn, ln, &dead);
            if(!dead && enter_body(leg_guard, copy_list(action), env)) {
                return 1;
            }
        }
        bool dead = false;
        const auto &leg_guard =
            conjoin(guard, make_ulnot(clone_subst(info.cond, env), fn, ln), fn, ln, &dead);
        return dead ? 0 : skip_past(leg_guard, copy_list(action), env);
    }

    case LoopInfo::Kind::FOREVER:
        // §2: the §7.3 back-edge with no exit test — the only way past it
        // is a break (§8).
        return enter_body(guard, action, env);
    }
    return 1;
}

/// The induced commits travelled as pragma markers, which any cloning
/// copies along; with the process's text final, each marker unwraps to
/// its nonblocking assignment and the walk's induced index takes the
/// pointer — stable from here, nothing clones again.
void ImplicitFsmElaboration::adopt_markers(const AST::Node::Ptr &node)
{
    if(!node) {
        return;
    }
    const auto &children = node->get_children();
    if(!children) {
        return;
    }
    for(const auto &child : *children) {
        const int kind = induced_marker_kind(child);
        if(kind == 0) {
            adopt_markers(child);
            continue;
        }
        const auto &nba = induced_marker_nba(child);
        if(!nba) {
            continue;
        }
        node->replace(child, AST::to_node(nba));
        if(kind == 3) {
            m_inline.captures.insert(nba.get());
            m_inline.counts.insert(nba.get());
        } else if(kind == 4) {
            m_inline.captures.insert(nba.get());
            m_inline.exits.insert(nba.get());
        } else if(kind == 1) {
            m_inline.captures.insert(nba.get());
        } else {
            m_inline.copyouts.insert(nba.get());
        }
    }
}

bool ImplicitFsmElaboration::contains_induced(const AST::Node::Ptr &node) const
{
    if(!node) {
        return false;
    }
    if(m_inline.captures.count(node.get()) || m_inline.copyouts.count(node.get())) {
        return true;
    }
    const auto &children = node->get_children();
    if(!children) {
        return false;
    }
    for(const auto &child : *children) {
        if(contains_induced(child)) {
            return true;
        }
    }
    return false;
}

bool ImplicitFsmElaboration::contains_exit_value(const AST::Node::Ptr &node) const
{
    if(!node) {
        return false;
    }
    if(m_inline.exits.count(node.get())) {
        return true;
    }
    const auto &children = node->get_children();
    if(!children) {
        return false;
    }
    for(const auto &child : *children) {
        if(contains_exit_value(child)) {
            return true;
        }
    }
    return false;
}

/// A cut-point-free subtree holding induced commits, emitted into an
/// action: reads substitute against a branch-local environment that the
/// captures and copy-outs update in program order — §13.3's immediate
/// visibility inside the branch — while each nested arm diverges on a
/// copy. The caller marks the committed targets branch-dependent in the
/// segment's own environment.
AST::Node::Ptr ImplicitFsmElaboration::emit_verbatim(const AST::Node::Ptr &stmt, Env &env,
                                                     std::set<std::string> &committed)
{
    const std::string &fn = stmt->get_filename();
    const int ln = stmt->get_line();

    if(stmt->is_node_type(AST::NodeType::NonblockingSubstitution) &&
       (m_inline.captures.count(stmt.get()) || m_inline.copyouts.count(stmt.get()))) {
        const auto &nba = AST::cast_to<AST::NonblockingSubstitution>(stmt);
        const auto &value = clone_subst(AST::to_node(nba->get_right()->get_var()), env);
        if(check_temp_reads(value, env)) {
            return nullptr;
        }
        env[nba_target(nba)] =
            m_inline.counts.count(stmt.get()) ? value : as_held_by(nba_target(nba), value);
        committed.insert(nba_target(nba));
        return AST::to_node(commit_like(nba, value, fn, ln));
    }

    if(stmt->is_node_type(AST::NodeType::Block)) {
        const auto &blk = AST::cast_to<AST::Block>(stmt);
        auto out = std::make_shared<AST::Node::List>();
        if(blk->get_statements()) {
            for(const auto &child : *blk->get_statements()) {
                if(!child) {
                    continue;
                }
                if(child->is_node_type(AST::NodeType::Var)) {
                    out->push_back(child->clone());
                    continue;
                }
                const auto &emitted = emit_verbatim(child, env, committed);
                if(!emitted) {
                    return nullptr;
                }
                out->push_back(emitted);
            }
        }
        return AST::to_node(std::make_shared<AST::Block>(out, blk->get_scope(), fn, ln));
    }

    if(stmt->is_node_type(AST::NodeType::SingleStatement)) {
        const auto &single = AST::cast_to<AST::SingleStatement>(stmt);
        if(single->get_statement() && contains_induced(single->get_statement())) {
            const auto &inner = emit_verbatim(single->get_statement(), env, committed);
            if(!inner) {
                return nullptr;
            }
            const auto &out = AST::cast_to<AST::SingleStatement>(stmt->clone());
            out->set_statement(inner);
            return AST::to_node(out);
        }
    }

    if(stmt->is_node_type(AST::NodeType::IfStatement) && contains_induced(stmt)) {
        const auto &ifs = AST::cast_to<AST::IfStatement>(stmt);
        const auto &cond = clone_subst(ifs->get_cond(), env);
        if(check_temp_reads(cond, env)) {
            return nullptr;
        }
        AST::Node::Ptr t;
        AST::Node::Ptr e;
        std::set<std::string> arm_committed;
        if(ifs->get_true_statement()) {
            Env arm_env = env;
            t = emit_verbatim(ifs->get_true_statement(), arm_env, arm_committed);
            if(!t) {
                return nullptr;
            }
        }
        if(ifs->get_false_statement()) {
            Env arm_env = env;
            e = emit_verbatim(ifs->get_false_statement(), arm_env, arm_committed);
            if(!e) {
                return nullptr;
            }
        }
        for(const auto &target : arm_committed) {
            env[target] = nullptr; // arm-dependent past this if
            committed.insert(target);
        }
        auto out = std::make_shared<AST::IfStatement>(fn, ln);
        out->set_cond(cond);
        out->set_true_statement(t);
        out->set_false_statement(e);
        return AST::to_node(out);
    }

    if(contains_induced(stmt)) {
        LOG_ERROR_N(stmt) << "a task call under this construct, inside a branch no cut point "
                          << "spans, is not lowered — hoist the call out of the branch, or put "
                          << "a wait inside it";
        return nullptr;
    }

    const auto &placed = clone_subst(stmt, env);
    if(check_temp_reads(placed, env)) {
        return nullptr;
    }
    return placed;
}

int ImplicitFsmElaboration::compile_process(const AST::Module::Ptr &module,
                                            const AST::Node::Ptr &parent,
                                            const AST::Pragmalist::Ptr &pragmalist,
                                            const AST::Initial::Ptr &initial,
                                            const std::string &prefix)
{
    // One state per wait, in source order (§4, §10.1); each wait is checked
    // for shape and clock uniformity as it is collected. Reconstruction is
    // the reset: a member added to the per-process state can never be
    // missed by a clear list.
    m_proc = ProcessState{};
    m_inline = InlineState{};
    m_proc.prefix = prefix;
    m_proc.module = module;
    m_proc.pragmalist = pragmalist;
    m_proc.iface_ports = collect_iface_ports(module);
    if(check_static_hier(AST::to_node(initial))) {
        return 1;
    }

    // §3: veriparse_encoding picks the state constants' shape.
    const auto &encoding = get_pragma(pragmalist, "veriparse_encoding");
    if(encoding) {
        const auto &expr = encoding->get_expression();
        std::string wanted;
        if(expr && expr->is_node_type(AST::NodeType::StringConst)) {
            wanted = AST::cast_to<AST::StringConst>(expr)->get_value();
        }
        if(wanted == "binary") {
            m_proc.encoding = Encoding::BINARY;
        } else if(wanted == "one_hot") {
            m_proc.encoding = Encoding::ONE_HOT;
        } else if(wanted == "gray") {
            m_proc.encoding = Encoding::GRAY;
        } else if(wanted == "output") {
            m_proc.encoding = Encoding::OUTPUT;
        } else {
            LOG_ERROR_N(pragmalist) << "veriparse_encoding is \"binary\", \"one_hot\", "
                                    << "\"gray\" or \"output\"";
            return 1;
        }
    }
    // The inliner ran per module; its induced commits arrived as pragma
    // markers, adopted here — unwrapped, and indexed by pointer for the
    // walk, stable because nothing clones after this point.
    adopt_markers(AST::to_node(initial));

    AST::Sens::Ptr clock;
    std::vector<AST::EventStatement::Ptr> waits;
    bool has_wait = false;
    if(collect_body(initial->get_statement(), waits, clock, has_wait, TempScope{})) {
        return 1;
    }

    if(!clock) {
        LOG_ERROR_N(initial) << "(* veriparse_fsm *) on an initial with no wait: "
                             << "there is nothing to compile";
        return 1;
    }

    if(check_called_functions(module, initial)) {
        return 1;
    }

    // §6: a temporary named after a module-level declaration — a register,
    // a port, a rolled for's index — is legal SystemVerilog shadowing, but
    // substitution and the by-name checks bind by name. Rejected, with the
    // one-word fix.
    for(const auto &elt : m_proc.temps) {
        if(find_declaration(module, elt.first)) {
            LOG_ERROR_N(elt.second)
                << "temporary '" << elt.first << "' shadows a module-level declaration: "
                << "substitution binds by name — rename it";
            return 1;
        }
    }

    AST::Node::Ptr enable;
    if(check_enable(waits, enable)) {
        return 1;
    }

    AST::Identifier::Ptr reset;
    bool active_low = false;
    if(find_reset(module, pragmalist, reset, active_low)) {
        return 1;
    }

    // Enumerate the path cover (§C.4): each state's outgoing transitions,
    // plus the entry paths from the top of the process to its first wait.
    FsmMachine machine;
    for(const auto &wait : waits) {
        State state;
        state.cut_points.push_back({machine.cut_point_count++, wait, ""});
        machine.states.push_back(state);
    }
    std::vector<Transition> entry;
    std::vector<Frame> frames;
    m_proc.process = initial;
    push_frame(frames, initial->get_statement());
    if(walk_paths(k_entry, nullptr, std::make_shared<AST::Node::List>(), frames, Env{}, {},
                  machine.states, entry)) {
        return 1;
    }

    // The statements before the first wait are the reset branch (§5.1): one
    // unconditional path. A branch there whose arms hold cut points would
    // make the state out of reset input-dependent.
    if(entry.size() != 1 || entry.front().guard) {
        // A fork whose arms all reach the same first wait carries no cut
        // point: it landed here because a decoded output takes a
        // conditional value in the init segment (§6.2 forces such a
        // branch onto the path cover).
        bool same_next = true;
        for(const auto &leg : entry) {
            same_next &= leg.next == entry.front().next;
        }
        if(same_next && !m_proc.decoded.empty()) {
            LOG_ERROR_N(initial)
                << "a decoded output takes a conditional value in the init segment: the "
                << "reset value is unconditional — assign it once before the branch, or "
                << "move the branch after the first wait";
        } else {
            LOG_ERROR_N(initial) << "a cut point inside a branch before the first wait: "
                                 << "the reset branch cannot fork";
        }
        return 1;
    }
    machine.init = entry.front().action;
    machine.entry = entry.front().next;

    // The hold state a one-shot parks in (§2) exists only when a path ends
    // the process, as none does in a perpetual machine. The walk gave it
    // the index past the last wait.
    if(m_proc.hold_needed) {
        State hold;
        hold.hold = true;
        machine.states.push_back(hold);
    }
    name_states(machine, prefix);

    if(check_init(machine)) {
        return 1;
    }

    if(build_decode(machine, entry)) {
        return 1;
    }

    if(run_fsm_pipeline(make_fsm_pipeline(m_options), machine, AST::to_node(initial))) {
        return 1;
    }

    if(encode(machine)) {
        return 1;
    }

    const auto &emitted = emit(module, clock, enable, reset, active_low, machine, prefix);
    if(!emitted) {
        return 1;
    }

    AST::Node::Ptr pragmalist_node = AST::to_node(pragmalist);
    AST::Node::Ptr parent_node = parent;
    pickup_statements(parent_node, pragmalist_node, emitted);
    return 0;
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
