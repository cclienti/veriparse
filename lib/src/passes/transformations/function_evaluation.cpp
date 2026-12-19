// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/function_evaluation.hpp>
#include <veriparse/passes/transformations/unbased_unsized.hpp>
#include <veriparse/passes/transformations/param_value.hpp>
#include <veriparse/passes/transformations/ast_replace.hpp>
#include <veriparse/passes/transformations/expression_evaluation.hpp>
#include <veriparse/passes/transformations/variable_folding.hpp>
#include <veriparse/passes/transformations/scope_elevator.hpp>
#include <veriparse/passes/analysis/dimensions.hpp>
#include <veriparse/passes/analysis/function.hpp>
#include <veriparse/passes/analysis/functioncall.hpp>
#include <veriparse/generators/verilog_generator.hpp>
#include <veriparse/logger/logger.hpp>
#include <veriparse/AST/nodes.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <atomic>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

namespace
{
// Effective name of a port: its own name or that of its inner declaration.
std::string port_name(const AST::Port::Ptr &p)
{
    if(!p->get_name().empty()) {
        return p->get_name();
    }
    if(p->get_decl()) {
        return p->get_decl()->get_name();
    }
    return std::string();
}

using Declarations = std::map<std::string, AST::Declaration::Ptr>;

/// Put in place of a size query of a declaration in @p known (`$bits(P)`)
/// what it gives: the type of an argument or a local is fixed where it is
/// declared (IEEE 1800-2017 §20.6.2, §20.7).
void resolve_queries(const AST::Node::Ptr &node, const AST::Node::Ptr &parent,
                     const Declarations &known)
{
    if(!node) {
        return;
    }
    if(node->is_node_type(AST::NodeType::SystemCall)) {
        const auto &query = AST::cast_to<AST::SystemCall>(node);
        const auto &args = query->get_args();
        const AST::Node::Ptr arg = args && args->size() == 1 ? args->front() : nullptr;
        if(arg && arg->is_node_type(AST::NodeType::Identifier) &&
           !AST::cast_to<AST::Identifier>(arg)->get_hier() &&
           !AST::cast_to<AST::Identifier>(arg)->get_scope()) {
            const auto found = known.find(AST::cast_to<AST::Identifier>(arg)->get_name());
            const AST::Node::Ptr size =
                found == known.end() ? nullptr : UnbasedUnsized::size_query(query, found->second);
            if(size && parent) {
                parent->replace(node, size);
                return;
            }
        }
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        resolve_queries(child, node, known);
    }
}

/// The same in the types of the declarations under @p node, in their order:
/// a type reads the arguments and the locals declared before it.
void resolve_declared_queries(const AST::Node::Ptr &node, Declarations &known)
{
    if(!node) {
        return;
    }
    if(node->is_node_type(AST::NodeType::Var) || node->is_node_category(AST::NodeType::Net)) {
        const auto &decl = AST::cast_to<AST::Declaration>(node);
        if(decl->get_type()) {
            resolve_queries(AST::to_node(decl->get_type()), node, known);
        }
        if(decl->get_unpacked_dims()) {
            for(const auto &dim : *decl->get_unpacked_dims()) {
                resolve_queries(AST::to_node(dim), node, known);
            }
        }
        known[decl->get_name()] = decl;
        return;
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        resolve_declared_queries(child, known);
    }
}

} // namespace

// The depth of calls evaluated when no other is asked for. What stops a
// recursion is the stack it uses: this count is not reached before.
constexpr std::int64_t default_max_depth = 1 << 16;

// Each call evaluated inside another one runs on the stack of the program,
// and takes more of it as its body nests statements and expressions. The
// calls stop when they have used this much, out of a stack of 8 MiB.
constexpr std::size_t default_max_stack = std::size_t(7) << 20;

class FunctionCallCounter
{
public:
    FunctionCallCounter() { s_recurse_counter--; }

    ~FunctionCallCounter() { s_recurse_counter++; }

    static void reset_max(std::int64_t max_value)
    {
        s_max_value = max_value;
        s_recurse_counter = max_value;
    }

    static int64_t get_max_configured() { return s_max_value; }

    static bool is_max_reached() { return s_recurse_counter < 0; }

    static int get_counter() { return s_recurse_counter.load(); }

    // True when no other call is being evaluated around this one.
    static bool is_outermost() { return s_recurse_counter == s_max_value - 1; }

    // The stack the calls being evaluated have used, the outermost one
    // being made at @p position when it is the one asking.
    static std::uintptr_t stack_used(std::uintptr_t position)
    {
        if(is_outermost()) {
            s_stack_base = position;
        }
        return position > s_stack_base ? position - s_stack_base : s_stack_base - position;
    }

private:
    static inline std::atomic<int64_t> s_max_value{default_max_depth};
    static inline std::atomic<int64_t> s_recurse_counter{default_max_depth};
    static inline std::uintptr_t s_stack_base{0};

public:
    static inline std::size_t s_max_stack{default_max_stack};
};

// The functions whose body is being evaluated, the outermost call first.
class ActiveFunction
{
public:
    explicit ActiveFunction(const AST::Function *function) { s_active.push_back(function); }

    ~ActiveFunction() { s_active.pop_back(); }

    // The number of calls of @p function being evaluated.
    static std::size_t count(const AST::Function *function)
    {
        return std::count(s_active.begin(), s_active.end(), function);
    }

    // True the first time it is asked for the function declared at @p place.
    static bool warn_once(const std::string &place) { return s_warned.insert(place).second; }

private:
    static inline thread_local std::vector<const AST::Function *> s_active;
    static inline thread_local std::set<std::string> s_warned;
};

void FunctionEvaluation::set_force_automatic() { s_force_auto = true; }

void FunctionEvaluation::reset_force_automatic() { s_force_auto = false; }

void FunctionEvaluation::set_max_recurse(std::int64_t max_recurse)
{
    FunctionCallCounter::reset_max(max_recurse);
}

void FunctionEvaluation::set_max_stack(std::size_t bytes)
{
    FunctionCallCounter::s_max_stack = bytes ? bytes : default_max_stack;
}

AST::Node::Ptr FunctionEvaluation::evaluate(const AST::FunctionCall::Ptr &function_call,
                                            const FunctionMap &function_map)
{
    FunctionCallCounter counter;

    // The calls around one that went too deep have no result either: they
    // make no other call, and the error is said once.
    if(counter.is_outermost()) {
        s_too_deep = false;
    } else if(s_too_deep) {
        return nullptr;
    }

    // A variable of this call tells where the stack is.
    const char here = 0;
    const std::uintptr_t stack_used = counter.stack_used(reinterpret_cast<std::uintptr_t>(&here));
    if(counter.is_max_reached() || stack_used > counter.s_max_stack) {
        s_too_deep = true;
        if(counter.is_max_reached()) {
            LOG_ERROR_N(function_call)
                << "function '" << function_call->get_name() << "' is called more than "
                << counter.get_max_configured() << " calls deep: the call is not evaluated";
        } else {
            LOG_ERROR_N(function_call)
                << "function '" << function_call->get_name() << "' is called too deep, "
                << (counter.get_max_configured() - counter.get_counter()) << " calls using "
                << (stack_used >> 10) << " KiB of stack: the call is not evaluated";
        }
        return nullptr;
    }

    const auto &function_name = function_call->get_name();
    const auto it_function = function_map.find(function_name);
    if(it_function == function_map.end()) {
        LOG_ERROR_N(function_call) << "declaration of function " << function_name << " not found";
        return nullptr;
    }

    const auto &function = it_function->second;
    if(!Analysis::Function::is_like_automatic(function)) {
        LOG_WARNING_N(function)
            << "function '" << function_name << "' is not evaluated (call line "
            << function_call->get_line() << "): it has an argument that is not an input, writes "
            << "a variable that is not its own, or keeps a value from one call to the next";
        if(!s_force_auto) {
            return nullptr;
        }
    }

    // A static function that calls itself shares its variables between the
    // two calls (IEEE 1800-2017 §13.4.2): the inner one writes over what the
    // outer one holds. A frame for each call would compute another value, so
    // the call is left as written.
    if(!s_force_auto && function->get_lifetime() != AST::Function::LifetimeEnum::AUTOMATIC &&
       ActiveFunction::count(function.get()) != 0) {
        if(ActiveFunction::warn_once(function->get_filename() + ':' +
                                     std::to_string(function->get_line()) + ':' + function_name)) {
            LOG_WARNING_N(function)
                << "static function '" << function_name << "' calls itself: its calls share "
                << "their variables, it is not evaluated; declare it automatic";
        }
        return nullptr;
    }
    const ActiveFunction active(function.get());

    const auto &function_copy = AST::cast_to<AST::Function>(it_function->second->clone());
    const auto &main_block =
        std::make_shared<AST::Block>(function_copy->get_filename(), function_copy->get_line());
    const auto &initial = std::make_shared<AST::Initial>(main_block, function_copy->get_filename(),
                                                         function_copy->get_line());

    const auto &main_stmts = get_input_declarations(function_copy, function_call);

    if(!main_stmts) {
        LOG_ERROR_N(function_call)
            << "invalid arguments in function call " << function_call->get_name();
        return nullptr;
    }

    // Construct a set of all input declaration name.
    std::set<std::string> decl_set;
    for(const auto &stmt : *main_stmts) {
        if(stmt->is_node_type(AST::NodeType::Var)) {
            decl_set.emplace(AST::cast_to<AST::Var>(stmt)->get_name());
        }
    }

    // Remove the body declarations of the inputs (the port direction declaration
    // and any backing variable), as we already grabbed them in the
    // get_input_declarations method.
    const auto &fct_stmts = function_copy->get_statements();
    for(auto it = fct_stmts->begin(); it != fct_stmts->end();) {
        const auto &stmt = *it;
        bool erased = false;

        if(stmt->is_node_type(AST::NodeType::Var) || stmt->is_node_category(AST::NodeType::Net)) {
            const auto &decl = AST::cast_to<AST::Declaration>(stmt);
            if(decl_set.count(decl->get_name())) {
                it = fct_stmts->erase(it);
                erased = true;
            }
        } else if(stmt->is_node_type(AST::NodeType::Port)) {
            const auto &port = AST::cast_to<AST::Port>(stmt);
            if(port->get_direction() != AST::Port::DirectionEnum::NONE &&
               decl_set.count(port_name(port))) {
                LOG_DEBUG << "removing " << port_name(port);
                it = fct_stmts->erase(it);
                erased = true;
            }
        }

        if(!erased) {
            ++it;
        }
    }

    // The sizes the types read of the arguments and the locals.
    Declarations known;
    for(const auto &stmt : *main_stmts) {
        resolve_declared_queries(stmt, known);
    }
    if(function_copy->get_return_type()) {
        resolve_queries(AST::to_node(function_copy->get_return_type()), function_copy, known);
    }
    for(const auto &stmt : *fct_stmts) {
        resolve_declared_queries(stmt, known);
    }

    // Append function statements with grabbed declarations.
    main_stmts->splice(main_stmts->end(), *fct_stmts);
    main_block->set_statements(main_stmts);

    // Start the processing.
    ScopeElevator().run(initial);
    VariableFolding variable_folding(function_map);
    // A `return expr;` in the body assigns the result to the function-name
    // variable, which is what get_state() reads back below (§13.4).
    variable_folding.set_return_target(function_name);
    // The function-name variable has the return type of the function.
    {
        DeclaredTypes::Type type{0, false};
        if(DeclaredTypes::type_of(function_copy->get_return_type(), type)) {
            variable_folding.set_return_type(type);
        }
    }
    variable_folding.run(initial);

    // A call made in the body went too deep: the error is already given.
    if(s_too_deep) {
        return nullptr;
    }

    // A fold is certified only when the interpreter fully modeled the body
    // (ADR-0005 §3.1.1): any construct it gave up on — a data-dependent branch or
    // return, an unresolved loop, an unmodeled statement — could change the
    // result, so the constant read below would be a guess. Leave the call
    // un-evaluated rather than fold it to a wrong constant (§12.8).
    if(!variable_folding.is_fully_interpreted()) {
        LOG_WARNING_N(function) << "function body was not fully interpreted; leaving call line "
                                << function_call->get_line() << " un-evaluated";
        return nullptr;
    }

    // Check for result.
    bool res_found;
    const auto &result = variable_folding.get_state(function_name, res_found);
    if(res_found) {
        return result;
    }

    LOG_WARNING_N(function) << "No result found to replace function call line "
                            << function_call->get_line();

    return nullptr;
};

namespace
{

struct Formal
{
    std::string name;
    AST::DataType::Ptr type;
    AST::Dimension::ListPtr unpacked;
    AST::Node::Ptr default_value;
};

// The formal parameters in order, each as (name, data type, unpacked
// dims). They are either ANSI args (Function::args) or, for the non-ANSI
// form, Port nodes in the body — the type then being carried by the port's
// own declaration or by a separate backing variable declaration.
std::vector<Formal> formals_of(const AST::Function::Ptr &function_decl)
{
    std::vector<Formal> params;

    const auto &args = function_decl->get_args();
    if(args && !args->empty()) {
        for(const auto &arg : *args) {
            params.push_back({arg->get_name(), arg->get_type(), arg->get_unpacked_dims(),
                              arg->get_default_value()});
        }
    } else {
        const auto &stmts = function_decl->get_statements();
        if(stmts) {
            for(const auto &stmt : *stmts) {
                if(!stmt->is_node_type(AST::NodeType::Port)) {
                    continue;
                }
                const auto &port = AST::cast_to<AST::Port>(stmt);
                if(port->get_direction() == AST::Port::DirectionEnum::NONE) {
                    continue;
                }

                const std::string name = port_name(port);

                // A separate body declaration (`reg [..] value;`) carries the
                // real type, overriding the port's implicit one.
                AST::DataType::Ptr type;
                AST::Dimension::ListPtr unpacked;
                for(const auto &s : *stmts) {
                    if(!s->is_node_type(AST::NodeType::Var) &&
                       !s->is_node_category(AST::NodeType::Net)) {
                        continue;
                    }
                    const auto &decl = AST::cast_to<AST::Declaration>(s);
                    if(decl->get_name() == name) {
                        type = decl->get_type();
                        unpacked = decl->get_unpacked_dims();
                        break;
                    }
                }
                if(!type && port->get_decl()) {
                    type = port->get_decl()->get_type();
                    unpacked = port->get_decl()->get_unpacked_dims();
                }

                params.push_back({name, type, unpacked, nullptr});
            }
        }
    }
    return params;
}

} // namespace

std::vector<AST::DataType::Ptr> FunctionEvaluation::formal_types(const AST::FunctionCall::Ptr &call,
                                                                 const FunctionMap &function_map)
{
    std::vector<AST::DataType::Ptr> types;
    if(call->get_hier()) {
        return types;
    }
    const auto function = function_map.find(call->get_name());
    if(function == function_map.end() || !function->second) {
        return types;
    }
    for(const Formal &formal : formals_of(function->second)) {
        types.push_back(formal.unpacked && !formal.unpacked->empty() ? nullptr : formal.type);
    }
    return types;
}

AST::Node::ListPtr
FunctionEvaluation::get_input_declarations(const AST::Function::Ptr &function_decl,
                                           const AST::FunctionCall::Ptr &function_call)
{
    const auto &decls = std::make_shared<AST::Node::List>();
    // A zero-argument call `f()` carries no args list at all.
    const auto &call_args =
        function_call->get_args() ? function_call->get_args() : std::make_shared<AST::Node::List>();

    const std::vector<Formal> params = formals_of(function_decl);

    // A function parameter behaves as a local (reg) variable initialized to
    // the call argument — or, for an omitted trailing actual, to the
    // formal's default (IEEE 1800-2017 §13.5.3).
    const auto make_param_var = [&function_call](const Formal &param, const AST::Node::Ptr &value) {
        const auto &var =
            std::make_shared<AST::Var>(function_call->get_filename(), function_call->get_line());
        var->set_name(param.name);
        if(param.type) {
            var->set_type(AST::cast_to<AST::DataType>(param.type->clone()));
        }
        if(param.unpacked) {
            var->set_unpacked_dims(AST::Dimension::clone_list(param.unpacked));
        }
        const auto &arg = value->clone();
        const auto &rvalue =
            std::make_shared<AST::Rvalue>(arg, arg->get_filename(), arg->get_line());
        var->set_init(rvalue);
        return var;
    };

    auto it_param = params.begin();
    auto it_args = call_args->begin();
    for(; it_param != params.end() && it_args != call_args->end(); ++it_param, ++it_args) {
        decls->push_back(make_param_var(*it_param, *it_args));
    }
    for(; it_param != params.end(); ++it_param) {
        if(!it_param->default_value) {
            LOG_ERROR_N(function_call)
                << "missing actual for argument '" << it_param->name << "' in call to "
                << function_call->get_name() << ", and no default (IEEE 1800-2017 §13.5.3)";
            return nullptr;
        }
        decls->push_back(make_param_var(*it_param, it_param->default_value));
    }

    if(it_args != call_args->end()) {
        LOG_ERROR_N(function_call) << "too many arguments in call to " << function_call->get_name();
        return nullptr;
    }

    return decls;
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
