// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include "implicit_fsm_detail.hpp"

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

namespace FsmDetail
{

int check_called_functions(const AST::Module::Ptr &module, const AST::Initial::Ptr &initial)
{
    const auto &calls = Analysis::Module::get_functioncall_nodes(AST::to_node(initial));
    if(!calls || calls->empty()) {
        return 0;
    }
    Analysis::Module::FunctionMap functions;
    Analysis::Module::get_function_dictionary(AST::to_node(module), functions);

    // Worklist over the call graph: a function is only as pure as what it
    // calls, so callees queue behind their callers.
    std::vector<std::string> worklist;
    std::set<std::string> checked;
    for(const auto &call : *calls) {
        worklist.push_back(call->get_name());
    }
    while(!worklist.empty()) {
        const auto name = worklist.back();
        worklist.pop_back();
        if(!checked.insert(name).second) {
            continue;
        }
        const auto &found = functions.find(name);
        if(found == functions.end()) {
            continue;
        }
        const auto &function = found->second;
        std::set<std::string> locals = {function->get_name()};
        const auto &args = function->get_args();
        std::set<std::string> aliases;
        if(args) {
            for(const auto &arg : *args) {
                const auto direction = arg->get_direction();
                if(direction == AST::Arg::DirectionEnum::REF ||
                   direction == AST::Arg::DirectionEnum::CONST_REF) {
                    // A reference formal reads its actual live — purity
                    // admits the read; a write through it is the side
                    // effect the model would miss, checked below.
                    if(function->get_lifetime() != AST::Function::LifetimeEnum::AUTOMATIC) {
                        LOG_ERROR_N(function) << "function '" << name << "': a ref argument needs "
                                              << "'function automatic' (IEEE 1800-2017 §13.5.2)";
                        return 1;
                    }
                    aliases.insert(arg->get_name());
                    locals.insert(arg->get_name());
                    continue;
                }
                if(direction != AST::Arg::DirectionEnum::INPUT &&
                   direction != AST::Arg::DirectionEnum::NONE) {
                    LOG_ERROR_N(function)
                        << "function '" << name << "' carries a non-input argument: a "
                        << "side effect in expression position the (R_p, s_p) model "
                        << "would miss silently";
                    return 1;
                }
                locals.insert(arg->get_name());
            }
        }
        std::set<std::string> targets;
        const auto &statements = function->get_statements();
        if(statements) {
            for(const auto &stmt : *statements) {
                // The impurity may hide in the body itself: a system call,
                // or a further function this worklist will visit.
                if(check_impure_calls(stmt)) {
                    return 1;
                }
                collect_declaration_names(stmt, locals);
                collect_driven(stmt, targets);
            }
        }
        const auto &nested = Analysis::Module::get_functioncall_nodes(AST::to_node(function));
        if(nested) {
            for(const auto &sub : *nested) {
                worklist.push_back(sub->get_name());
            }
        }
        for(const auto &target : targets) {
            if(aliases.count(target)) {
                LOG_ERROR_N(function)
                    << "function '" << name << "' writes through reference argument '" << target
                    << "': a side effect in expression position the "
                    << "(R_p, s_p) model would miss silently — and a 'const ref' may "
                    << "not be written at all (IEEE 1800-2017 §13.5.2)";
                return 1;
            }
            if(!locals.count(target)) {
                LOG_ERROR_N(function)
                    << "function '" << name << "' writes non-local '" << target
                    << "': a side effect in expression position the (R_p, s_p) model "
                    << "would miss silently — pure functions are accepted";
                return 1;
            }
        }
    }

    // §13.5.2 on the process's own call sites: a reference formal must bind
    // a variable actual, never a net. Only the process-level calls resolve
    // against module scope; a call nested in a function body binds that
    // function's locals, which the loop above already vetted.
    for(const auto &call : *calls) {
        const auto &found = functions.find(call->get_name());
        if(found == functions.end() || !found->second->get_args() || !call->get_args()) {
            continue;
        }
        auto actual_it = call->get_args()->begin();
        for(const auto &arg : *found->second->get_args()) {
            if(actual_it == call->get_args()->end()) {
                break;
            }
            const AST::Node::Ptr actual = *actual_it;
            ++actual_it;
            if(arg->get_direction() != AST::Arg::DirectionEnum::REF &&
               arg->get_direction() != AST::Arg::DirectionEnum::CONST_REF) {
                continue;
            }
            AST::Identifier::Ptr base;
            if(actual && actual->is_node_type(AST::NodeType::Identifier)) {
                base = AST::cast_to<AST::Identifier>(actual);
            } else {
                base = select_base(actual);
            }
            if(!base) {
                continue;
            }
            const std::string &aname = base->get_name();
            if(is_net_signal(module, aname)) {
                log_net_actual(AST::to_node(call), "function", call->get_name(), arg->get_name(),
                               aname);
                return 1;
            }
        }
    }
    return 0;
}

/// Whether two conditions are structural complements: X against !X on
/// either side, the walk's own Eq/NotEq pairs over equal operands, or two
/// equalities pinning one expression to different folded constants.

std::set<std::string> reached_tasks(const AST::Node::Ptr &node,
                                    const std::map<std::string, AST::Task::Ptr> &tasks)
{
    std::set<std::string> reached;
    std::set<std::string> called;
    collect_call_names(node, called);
    while(!called.empty()) {
        const std::string name = *called.begin();
        called.erase(called.begin());
        const auto task = tasks.find(name);
        if(task != tasks.end() && reached.insert(name).second) {
            collect_call_names(AST::to_node(task->second), called);
        }
    }
    return reached;
}

namespace
{

using TaskMap = std::map<std::string, AST::Task::Ptr>;

/// The processes of a module, also those inside a generate block.
void collect_processes(const AST::Node::Ptr &node, AST::Node::List &processes)
{
    if(!node || node->is_node_type(AST::NodeType::Task) ||
       node->is_node_type(AST::NodeType::Function)) {
        return;
    }
    if(node->is_node_type(AST::NodeType::Initial) ||
       node->is_node_category(AST::NodeType::Always)) {
        processes.push_back(node);
        return;
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        collect_processes(child, processes);
    }
}

void collect_variables(const AST::Node::Ptr &node, AST::Var::List &variables)
{
    if(!node) {
        return;
    }
    if(node->is_node_type(AST::NodeType::Var)) {
        variables.push_back(AST::cast_to<AST::Var>(node));
        return;
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        collect_variables(child, variables);
    }
}

/// The initial values of the variables declared in a process or in a task.
/// @p is_static is the lifetime of a variable that does not say it.
int check_initial_values(const AST::Node::Ptr &node, bool is_static)
{
    AST::Var::List variables;
    collect_variables(node, variables);
    int ret = 0;
    for(const AST::Var::Ptr &var : variables) {
        // A constant has the same value at each entry.
        if(!var->get_init() || var->get_is_const()) {
            continue;
        }
        if(var->get_lifetime() == AST::Var::LifetimeEnum::STATIC) {
            LOG_ERROR_N(var) << "static variable '" << var->get_name()
                             << "' has an initial value: it takes it once and keeps its value "
                             << "from one entry to the next (IEEE 1800-2017 §6.21), which the "
                             << "lowering does not do — declare it in the module, give it its "
                             << "value before the first wait, and assign it with '<='";
            ret = 1;
        } else if(var->get_lifetime() == AST::Var::LifetimeEnum::NONE && is_static) {
            LOG_WARNING_N(var) << "variable '" << var->get_name()
                               << "' has an initial value and no lifetime: the lowering gives it "
                               << "this value at each entry, a simulator may give it once — "
                               << "write 'automatic' (IEEE 1800-2017 §6.21)";
        }
    }
    return ret;
}

/// Refuse in a task body the system tasks that the lowering does not copy
/// (§6.5), before the inlined copy is refused for what follows from one.
int check_system_tasks(const AST::Node::Ptr &node)
{
    if(!node) {
        return 0;
    }
    if(node->is_node_type(AST::NodeType::SingleStatement)) {
        const auto &call = AST::cast_to<AST::SingleStatement>(node)->get_statement();
        if(call && call->is_node_type(AST::NodeType::SystemCall) && !is_system_task(call)) {
            LOG_ERROR_N(call) << "system task '$"
                              << AST::cast_to<AST::SystemCall>(call)->get_syscall()
                              << "' in a task of a marked process: only the tasks that print or "
                              << "end the simulation are copied, one that writes a signal or "
                              << "reads its arguments later is not";
            return 1;
        }
    }
    int ret = 0;
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        ret |= check_system_tasks(child);
    }
    return ret;
}

/// Whether the statement only prints or ends the simulation: the action an
/// assertion may have before the first wait (§5.1).
bool only_prints(const AST::Node::Ptr &node)
{
    if(!node) {
        return true;
    }
    if(node->is_node_type(AST::NodeType::Block)) {
        const auto &stmts = AST::cast_to<AST::Block>(node)->get_statements();
        return !stmts || std::all_of(stmts->begin(), stmts->end(), only_prints);
    }
    if(node->is_node_category(AST::NodeType::ImmediateAssertion)) {
        const auto &assertion = AST::cast_to<AST::ImmediateAssertion>(node);
        return only_prints(assertion->get_pass_statement()) &&
               only_prints(assertion->get_fail_statement());
    }
    return is_system_task(node);
}

/// The time function (IEEE 1800-2017 §20.3) that the value of a `<=` under
/// @p node reads, if any.
AST::Node::Ptr find_time_in_commit(const AST::Node::Ptr &node)
{
    if(!node) {
        return nullptr;
    }
    if(node->is_node_type(AST::NodeType::NonblockingSubstitution)) {
        const auto &nba = AST::cast_to<AST::NonblockingSubstitution>(node);
        return find_impure_call(AST::to_node(nba->get_right()), false);
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        if(const auto &found = find_time_in_commit(child)) {
            return found;
        }
    }
    return nullptr;
}

/// Whether the task has storage that all its calls share.
bool has_static_storage(const AST::Task::Ptr &task)
{
    if(task->get_args() && !task->get_args()->empty()) {
        return true;
    }
    AST::Var::List variables;
    collect_variables(AST::to_node(task), variables);
    return std::any_of(variables.begin(), variables.end(), [](const AST::Var::Ptr &var) {
        return var->get_lifetime() != AST::Var::LifetimeEnum::AUTOMATIC && !var->get_is_const();
    });
}

} // namespace

int check_static_storage(const AST::Module::Ptr &module)
{
    TaskMap tasks;
    const auto &task_nodes = Analysis::Module::get_task_nodes(AST::to_node(module));
    if(task_nodes) {
        for(const auto &task : *task_nodes) {
            tasks[task->get_name()] = task;
        }
    }
    const bool static_module = module->get_lifetime() != AST::Module::LifetimeEnum::AUTOMATIC;
    const auto is_static = [static_module](const AST::Task::Ptr &task) {
        return task->get_lifetime() == AST::Task::LifetimeEnum::NONE
                   ? static_module
                   : task->get_lifetime() == AST::Task::LifetimeEnum::STATIC;
    };

    int ret = 0;
    std::set<std::string> lowered;
    for(const auto &pair : collect_marked(module)) {
        ret |= check_initial_values(pair.second, static_module);
        const auto reached = reached_tasks(pair.second, tasks);
        lowered.insert(reached.begin(), reached.end());
    }

    std::map<std::string, std::size_t> callers;
    AST::Node::List processes;
    collect_processes(AST::to_node(module), processes);
    for(const AST::Node::Ptr &process : processes) {
        for(const std::string &name : reached_tasks(process, tasks)) {
            ++callers[name];
        }
    }

    for(const std::string &name : lowered) {
        const AST::Task::Ptr &task = tasks.at(name);
        ret |= check_initial_values(AST::to_node(task), is_static(task));
        ret |= check_system_tasks(AST::to_node(task));
        if(callers[name] < 2 || !is_static(task) || !has_static_storage(task)) {
            continue;
        }
        // The wait may be in a task that this one calls.
        bool waits = contains_event_statement(AST::to_node(task));
        for(const std::string &callee : reached_tasks(AST::to_node(task), tasks)) {
            waits = waits || contains_event_statement(AST::to_node(tasks.at(callee)));
        }
        if(waits) {
            LOG_ERROR_N(task) << "static task '" << name
                              << "' holds a wait and is called from several processes: its calls "
                              << "share one storage for the arguments and the locals (IEEE "
                              << "1800-2017 §13.3.1), and one may overwrite the values of "
                              << "another — make the task automatic, or write one per process";
            ret = 1;
        }
    }
    return ret;
}

} // namespace FsmDetail

using namespace FsmDetail;

int ImplicitFsmElaboration::check_wait(const AST::EventStatement::Ptr &event, AST::Sens::Ptr &clock)
{
    const auto &senslist = event->get_senslist();
    if(!senslist || !senslist->get_list() || senslist->get_list()->size() != 1) {
        LOG_ERROR_N(event) << "a marked process waits on exactly one event "
                           << "term: one clock, one edge";
        return 1;
    }

    const auto &sens = senslist->get_list()->front();
    if(sens->get_type() != AST::Sens::TypeEnum::POSEDGE &&
       sens->get_type() != AST::Sens::TypeEnum::NEGEDGE) {
        LOG_ERROR_N(event) << "a marked process waits on a clock edge — "
                           << "posedge or negedge, never a level";
        return 1;
    }

    if(!sens->get_sig() || !sens->get_sig()->is_node_type(AST::NodeType::Identifier)) {
        LOG_ERROR_N(event) << "a marked process waits on a plain clock signal";
        return 1;
    }

    // The `iff` enable is read at every state's entry (§5.3): the least
    // stable place of all for an impure call.
    if(check_impure_calls(sens->get_condition())) {
        return 1;
    }

    if(!clock) {
        clock = sens;
        return 0;
    }

    const auto &clock_name =
        Analysis::Statement::identifier_key(AST::cast_to<AST::Identifier>(clock->get_sig()));
    const auto &sens_name =
        Analysis::Statement::identifier_key(AST::cast_to<AST::Identifier>(sens->get_sig()));
    if(clock_name != sens_name || clock->get_type() != sens->get_type()) {
        LOG_ERROR_N(event) << "cut point over '" << sens_name
                           << "' disagrees with the process clock '" << clock_name
                           << "': one clock, one edge, per process";
        return 1;
    }

    return 0;
}

int ImplicitFsmElaboration::check_enable(const std::vector<AST::EventStatement::Ptr> &waits,
                                         AST::Node::Ptr &enable)
{
    std::vector<AST::EventStatement::Ptr> bare;
    std::vector<AST::EventStatement::Ptr> qualified;
    for(const auto &wait : waits) {
        const auto &sens = wait->get_senslist()->get_list()->front();
        if(sens->get_condition()) {
            qualified.push_back(wait);
        } else {
            bare.push_back(wait);
        }
    }

    if(qualified.empty()) {
        enable = nullptr;
        return 0;
    }

    // Some waits qualified and some bare is almost always an oversight, and
    // it is not repairable by guessing: adding or dropping an enable changes
    // the machine. The message names the odd waits out and the ones they
    // disagree with (§5.3). Lines are deduplicated: waits replicated by
    // unrolling share one source line and are one wait to the author.
    if(!bare.empty()) {
        const bool bare_odd = bare.size() <= qualified.size();
        const auto &odd = bare_odd ? bare : qualified;
        const auto &rest = bare_odd ? qualified : bare;
        auto lines_of = [](const std::vector<AST::EventStatement::Ptr> &group) {
            std::set<int> lines;
            for(const auto &wait : group) {
                lines.insert(wait->get_line());
            }
            std::vector<std::string> strs;
            for(int line : lines) {
                strs.push_back(std::to_string(line));
            }
            return std::make_pair(lines.size(), Misc::StringUtils::join(", ", strs));
        };
        const auto &odd_lines = lines_of(odd);
        const auto &rest_lines = lines_of(rest);
        auto describe = [](const std::pair<std::size_t, std::string> &lines) {
            return (lines.first > 1 ? "the waits at lines " : "the wait at line ") + lines.second;
        };
        LOG_ERROR_N(odd.front()) << describe(odd_lines)
                                 << (odd_lines.first > 1 ? " carry" : " carries")
                                 << (bare_odd ? " no `iff`" : " an `iff`") << " while "
                                 << describe(rest_lines)
                                 << (rest_lines.first > 1 ? " carry" : " carries")
                                 << (bare_odd ? " one" : " none")
                                 << ": a chip enable qualifies every transition or none";
        return 1;
    }

    const auto &reference = qualified.front()->get_senslist()->get_list()->front()->get_condition();
    for(std::size_t i = 1; i < qualified.size(); ++i) {
        const auto &wait = qualified[i];
        const auto &condition = wait->get_senslist()->get_list()->front()->get_condition();
        if(!reference->is_equal(condition, false)) {
            LOG_ERROR_N(wait) << "the wait at line " << wait->get_line()
                              << " carries a different `iff` "
                              << "condition than the wait at line " << qualified.front()->get_line()
                              << ": a uniform chip enable is one condition for the whole machine — "
                              << "gating states differently is a separate feature";
            return 1;
        }
    }

    enable = reference;
    return 0;
}

int ImplicitFsmElaboration::find_reset(const AST::Module::Ptr &module,
                                       const AST::Pragmalist::Ptr &pragmalist,
                                       AST::Identifier::Ptr &reset_id, bool &active_low)
{
    // §5: the author states the reset. A name says nothing about the role
    // of a signal or its active level, so neither is read from it.
    const auto &reset = get_pragma(pragmalist, "veriparse_reset");
    if(!reset) {
        LOG_ERROR_N(pragmalist) << "the marked process names no reset: add "
                                << "veriparse_reset = \"<signal>\" to its attributes, and "
                                << "veriparse_reset_level = 0 when the reset is active low";
        return 1;
    }
    const auto &expr = reset->get_expression();
    std::string reset_name;
    if(expr && expr->is_node_type(AST::NodeType::StringConst)) {
        reset_name = AST::cast_to<AST::StringConst>(expr)->get_value();
        reset_id = parse_path(reset_name, pragmalist->get_filename(), pragmalist->get_line());
    } else if(expr && expr->is_node_type(AST::NodeType::Identifier)) {
        reset_id = AST::cast_to<AST::Identifier>(expr);
        if(check_static_hier(expr)) {
            return 1;
        }
        reset_name = Analysis::Statement::identifier_key(reset_id);
    } else {
        LOG_ERROR_N(pragmalist) << "veriparse_reset names the reset signal, "
                                << "as a string or an identifier";
        return 1;
    }

    // A member of an interface port is a signal of the machine (§6.3).
    // Otherwise the reset is a port or an internal signal, such as a reset
    // synchronized in the module.
    bool known = false;
    if(reset_id && reset_id->get_hier()) {
        known = hier_is_iface_member(reset_id, m_proc.iface_ports);
    } else if(reset_id) {
        const auto &inputs = Analysis::Module::get_input_names(AST::to_node(module));
        const auto &decl = find_declaration(module, reset_name);
        known = std::find(inputs.begin(), inputs.end(), reset_name) != inputs.end() ||
                std::dynamic_pointer_cast<AST::Net>(decl) ||
                std::dynamic_pointer_cast<AST::Var>(decl);
    }
    if(!known) {
        LOG_ERROR_N(pragmalist) << "veriparse_reset names '" << reset_name
                                << "', which is neither a signal of the module nor a member "
                                << "of one of its interface ports";
        return 1;
    }

    // §3: active high unless veriparse_reset_level says otherwise,
    // veriparse_reset_kind picks the always_ff's reset flavour.
    active_low = false;
    const auto &level = get_pragma(pragmalist, "veriparse_reset_level");
    if(level) {
        mpz_class value;
        if(!level->get_expression() ||
           !ExpressionEvaluation().evaluate_position(level->get_expression(), value) ||
           (value != 0 && value != 1)) {
            LOG_ERROR_N(pragmalist) << "veriparse_reset_level is 0 or 1";
            return 1;
        }
        active_low = value == 0;
    }
    const auto &kind = get_pragma(pragmalist, "veriparse_reset_kind");
    if(kind) {
        const auto &expr = kind->get_expression();
        std::string wanted;
        if(expr && expr->is_node_type(AST::NodeType::StringConst)) {
            wanted = AST::cast_to<AST::StringConst>(expr)->get_value();
        }
        if(wanted != "sync" && wanted != "async") {
            LOG_ERROR_N(pragmalist) << "veriparse_reset_kind is \"sync\" or \"async\"";
            return 1;
        }
        m_proc.async_reset = wanted == "async";
    }
    return 0;
}

int ImplicitFsmElaboration::check_init(const FsmMachine &machine)
{
    const auto &init_stmts = machine.init;
    const auto &states = machine.states;

    // Registers of the process: every nonblocking target anywhere in it,
    // the branches an action keeps verbatim included.
    std::set<std::string> process_regs;
    if(collect_targets_list(init_stmts, process_regs)) {
        return 1;
    }
    for(const auto &state : states) {
        for(const auto &transition : state.out) {
            if(collect_targets_list(transition.action, process_regs)) {
                return 1;
            }
        }
    }

    // §5.1: the reset branch loads reset values once. Emitted under
    // `if (!rst)` a preamble branch would be re-evaluated on every reset
    // cycle — the source initial evaluates it exactly once — and an arm
    // that skips a register leaves it with no reset value.
    for(const auto &stmt : *init_stmts) {
        if(stmt->is_node_type(AST::NodeType::IfStatement) ||
           stmt->is_node_type(AST::NodeType::CaseStatement)) {
            LOG_ERROR_N(stmt) << "a branch before the first wait, or an assertion whose "
                              << "action does more than print: the reset branch loads reset "
                              << "values once, while emitted into the reset arm it would be "
                              << "re-evaluated on every reset cycle — move it after the "
                              << "first wait";
            return 1;
        }
        // The source reads the time once, at time zero; the reset branch
        // would read it at every clock edge of the reset.
        if(const auto &call = find_time_in_commit(stmt)) {
            LOG_ERROR_N(call) << "'$" << AST::cast_to<AST::SystemCall>(call)->get_syscall()
                              << "' in the value of a '<=' before the first wait: the reset "
                              << "branch would read it at every clock edge of the reset, "
                              << "where the source reads it once — assign it after the "
                              << "first wait";
            return 1;
        }
        // An assertion is copied there with its actions, which run at each
        // of these cycles: one that commits would give a reset value that
        // depends on the condition.
        if(stmt->is_node_category(AST::NodeType::ImmediateAssertion) && !only_prints(stmt)) {
            LOG_ERROR_N(stmt) << "an assertion before the first wait has an action that does "
                              << "more than print: it is copied into the reset branch, where "
                              << "it would run at every cycle of the reset — keep an action "
                              << "that prints, or move the assertion after the first wait";
            return 1;
        }
    }

    // A preamble read of a process register is a read of the empty entry
    // store: nothing is assigned at reset entry — its own '<=' commits only
    // at the clock edge (§5.1, §6).
    for(const auto &stmt : *init_stmts) {
        std::set<std::string> reads;
        collect_reads(stmt, reads);
        for(const auto &read : reads) {
            if(process_regs.count(read)) {
                LOG_ERROR_N(stmt) << "the preamble reads register '" << read
                                  << "': nothing is assigned at reset entry, so the reset "
                                  << "value would be undefined";
                return 1;
            }
        }
    }

    return 0;
}

/// Every name driven outside @p pragmalist: other processes and continuous
/// assigns — their block-locals subtracted, their called tasks' writes
/// included — and instance output/inout connections when the instantiated
/// definition is in @p modules (a black box is skipped): what the §6.2
/// stability scan takes for an input.
void collect_foreign_drivers(const AST::Module::Ptr &module, const AST::Pragmalist::Ptr &pragmalist,
                             const Analysis::Module::ModulesMap *modules,
                             std::set<std::string> &others)
{
    const auto &tasks = Analysis::Module::get_task_nodes(AST::to_node(module));
    const auto &items = module->get_items();
    if(items) {
        for(const auto &item : *items) {
            if(item.get() == static_cast<AST::Node *>(pragmalist.get())) {
                continue;
            }
            // An instance drives whatever its output and inout ports
            // connect to — visible when the instantiated module's
            // definition is in the map, skipped as a black box when not.
            if(item->is_node_type(AST::NodeType::Instancelist) && modules) {
                const auto &instancelist = AST::cast_to<AST::Instancelist>(item);
                const auto &definition = modules->find(instancelist->get_module());
                const auto &instances = instancelist->get_instances();
                if(definition == modules->end() || !instances) {
                    continue;
                }
                const auto &def_ports = definition->second->get_ports();
                for(const auto &instance : *instances) {
                    const auto &connections = instance->get_portlist();
                    if(!connections || !def_ports) {
                        continue;
                    }
                    std::size_t position = 0;
                    for(const auto &connection : *connections) {
                        // Resolve the connected port's NAME — given, or
                        // positional through the header — then its
                        // direction, which a non-ANSI module states in
                        // its body, not its header.
                        std::string port_name = connection->get_name();
                        if(port_name.empty() && position < def_ports->size()) {
                            auto it_port = def_ports->begin();
                            std::advance(it_port, position);
                            port_name = header_port_name(*it_port);
                        }
                        ++position;
                        const auto direction = child_port_direction(definition->second, port_name);
                        if(direction == AST::Port::DirectionEnum::OUTPUT ||
                           direction == AST::Port::DirectionEnum::INOUT) {
                            collect_lvalue_bases(connection->get_value(), others);
                        }
                    }
                }
                continue;
            }
            if(!item->is_node_type(AST::NodeType::Always) &&
               !item->is_node_type(AST::NodeType::AlwaysFF) &&
               !item->is_node_type(AST::NodeType::AlwaysComb) &&
               !item->is_node_type(AST::NodeType::AlwaysLatch) &&
               !item->is_node_type(AST::NodeType::Initial) &&
               !item->is_node_type(AST::NodeType::Assign) &&
               !item->is_node_type(AST::NodeType::Pragmalist) &&
               !item->is_node_type(AST::NodeType::GenerateStatement)) {
                continue;
            }
            // Per item: what it drives, minus what it declares — a
            // block-local shadowing the register's name is its own
            // variable. A task it calls writes on its behalf.
            std::set<std::string> driven, declared, called;
            collect_driven(item, driven);
            collect_declaration_names(item, declared);
            collect_call_names(item, called);
            if(tasks) {
                for(const auto &task : *tasks) {
                    if(!called.count(task->get_name())) {
                        continue;
                    }
                    const auto &statements = task->get_statements();
                    if(statements) {
                        for(const auto &stmt : *statements) {
                            collect_driven(stmt, driven);
                            collect_declaration_names(stmt, declared);
                        }
                    }
                    const auto &targs = task->get_args();
                    if(targs) {
                        for(const auto &arg : *targs) {
                            declared.insert(arg->get_name());
                        }
                    }
                }
            }
            for(const auto &name : driven) {
                if(!declared.count(name)) {
                    others.insert(name);
                }
            }
        }
    }
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
