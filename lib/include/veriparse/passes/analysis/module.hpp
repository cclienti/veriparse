// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_PASSES_ANALYSIS_MODULE
#define VERIPARSE_PASSES_ANALYSIS_MODULE

#include "veriparse/AST/function.hpp"
#include <vector>
#include <map>
#include <string>

#include <veriparse/AST/node_cast.hpp>
#include <veriparse/AST/nodes.hpp>

#include <veriparse/passes/analysis/search.hpp>

namespace Veriparse
{
namespace Passes
{
namespace Analysis
{

class Module : public StandardSearch
{
public:
    Module() = delete;

    using ModulesMap = std::map<std::string, AST::Module::Ptr>;
    using InterfacesMap = std::map<std::string, AST::Interface::Ptr>;
    using FunctionMap = std::map<std::string, AST::Function::Ptr>;

    /**
     * @brief Fill the map with all modules found in the
     * node_list.
     *
     * The key will be the module name string and the value
     * the module AST.
     */
    static int get_module_dictionary(const AST::Node::ListPtr &node_list, ModulesMap &modules_map);

    /**
     * @brief Fill the map with all modules found in the
     * node.
     *
     * The key will be the module name string and the value
     * the module AST.
     */
    static int get_module_dictionary(const AST::Node::Ptr &node, ModulesMap &modules_map);

    /**
     * @brief Return all module nodes
     */
    static AST::Module::ListPtr get_module_nodes(AST::Node::Ptr node);

    /**
     * @brief Return all module names
     */
    static std::vector<std::string> get_module_names(AST::Node::Ptr node);

    /**
     * @brief Fill the map with all interfaces found in the node_list.
     *
     * The key will be the interface name string and the value the
     * interface AST.
     */
    static int get_interface_dictionary(const AST::Node::ListPtr &node_list,
                                        InterfacesMap &interfaces_map);

    /**
     * @brief Fill the map with all interfaces found in the node.
     *
     * The key will be the interface name string and the value the
     * interface AST.
     */
    static int get_interface_dictionary(const AST::Node::Ptr &node, InterfacesMap &interfaces_map);

    /**
     * @brief Return all interface nodes
     */
    static AST::Interface::ListPtr get_interface_nodes(AST::Node::Ptr node);

    /**
     * @brief Return all parameters nodes.
     */
    static AST::Param::ListPtr get_parameter_nodes(AST::Node::Ptr node);

    /**
     * @brief True if the module holds a (* veriparse_fsm *) marked process
     * anywhere in its body, generate blocks included (ADR-0014 §2).
     */
    static bool has_veriparse_fsm_mark(const AST::Node::Ptr &module);

    /**
     * @brief Return all overridable parameter declarations — value (Param)
     * and type (TypeParam) parameters interleaved in declaration order, as
     * positional instantiation actuals bind (IEEE 1800-2017 §23.10).
     */
    static AST::Declaration::ListPtr get_parameter_decl_nodes(AST::Node::Ptr node);

    /**
     * @brief Return a parameter declaration's default: a value parameter
     * defaults through its value, a type parameter through its declared
     * type. Null when the declaration carries no default (or is neither).
     */
    static AST::Node::Ptr get_parameter_default(const AST::Declaration::Ptr &decl);

    /**
     * @brief Return all parameters names.
     */
    static std::vector<std::string> get_parameter_names(AST::Node::Ptr node);

    /**
     * @brief Return all parameters nodes.
     *
     * It returns the port nodes in the module port declaration. It
     * takes into account the correct order of declaration. It does not
     * take into account the IODir nodes declared in the module
     * statements.
     */
    static AST::Node::ListPtr get_port_nodes(AST::Node::Ptr node);

    /**
     * @brief Return all parameters names.
     *
     * It retrieves the port names in the module port declaration. It
     * takes into account the correct order of declaration. It does not
     * take into account the IODir names declared in the module
     * statements.
     */
    static std::vector<std::string> get_port_names(AST::Node::Ptr node);

    /**
     * @brief Return all localparams nodes.
     */
    static AST::Param::ListPtr get_localparam_nodes(AST::Node::Ptr node);

    /**
     * @brief Return all localparams names.
     */
    static std::vector<std::string> get_localparam_names(AST::Node::Ptr node);

    /**
     * @brief Fill the map with all function definitions found in the
     * nodes.
     *
     * The key will be the function name string and the value
     * the function definition AST.
     */
    static int get_function_dictionary(const AST::Node::ListPtr &node_list,
                                       FunctionMap &function_map);

    /**
     * @brief Fill the map with all function definitions found in the
     * node.
     *
     * The key will be the function name string and the value
     * the function definition AST.
     */
    static int get_function_dictionary(const AST::Node::Ptr &node, FunctionMap &function_map);

    /**
     * @brief True when the node is the attribute list that holds a
     * `(* veriparse_fsm *)` process (ADR-0014).
     */
    static bool is_fsm_mark(const AST::Node::Ptr &node);

    /**
     * @brief Return all functions nodes.
     */
    static AST::Function::ListPtr get_function_nodes(AST::Node::Ptr node);

    /**
     * @brief Return all functions names.
     */
    static std::vector<std::string> get_function_names(AST::Node::Ptr node);

    /**
     * @brief Return all tasks nodes.
     */
    static AST::Task::ListPtr get_task_nodes(AST::Node::Ptr node);

    /**
     * @brief Return all tasks names.
     */
    static std::vector<std::string> get_task_names(AST::Node::Ptr node);

    /**
     * @brief Return all subroutine call nodes — the Call category: the neutral
     * statement Call plus its FunctionCall/TaskCall refinements.
     *
     * NOTE: wider than the retired get_taskcall_nodes(), which returned
     * statement task calls only. This includes every expression-position
     * FunctionCall (RHS of assigns, port connections, nested call arguments).
     * Statement-vs-expression position is not recoverable from the node type
     * alone (IEEE 1800-2017 §13.4.1); callers needing statement calls only
     * must filter by parent context.
     */
    static AST::Call::ListPtr get_call_nodes(AST::Node::Ptr node);

    /**
     * @brief Return all subroutine call names (Call category — see the
     * get_call_nodes() note on scope).
     */
    static std::vector<std::string> get_call_names(AST::Node::Ptr node);

    /**
     * @brief Return all system call nodes.
     */
    static AST::SystemCall::ListPtr get_systemcall_nodes(AST::Node::Ptr node);

    /**
     * @brief Return all system call names.
     */
    static std::vector<std::string> get_systemcall_names(AST::Node::Ptr node);

    /**
     * @brief Return all function call nodes.
     */
    static AST::FunctionCall::ListPtr get_functioncall_nodes(AST::Node::Ptr node);

    /**
     * @brief Return all function call names.
     */
    static std::vector<std::string> get_functioncall_names(AST::Node::Ptr node);

    /**
     * @brief Return all lvalues nodes.
     */
    static AST::Lvalue::ListPtr get_lvalue_nodes(AST::Node::Ptr node);

    /**
     * @brief Return all rvalues nodes.
     */
    static AST::Rvalue::ListPtr get_rvalue_nodes(AST::Node::Ptr node);

    /**
     * @brief Return all rvalues identifier nodes.
     */
    static AST::Identifier::ListPtr get_rvalue_identifier_nodes(AST::Node::Ptr node);

    /**
     * @brief Return all rvalues identifier names.
     */
    static std::vector<std::string> get_rvalue_identifier_names(AST::Node::Ptr node);

    /**
     * @brief Return all input, output and inout port nodes.
     */
    static AST::Port::ListPtr get_iodir_nodes(AST::Node::Ptr node);

    /**
     * @brief Return all input, output and inout port names.
     */
    static std::vector<std::string> get_iodir_names(AST::Node::Ptr node);

    /**
     * @brief Return all output nodes.
     */
    static AST::Port::ListPtr get_output_nodes(AST::Node::Ptr node);

    /**
     * @brief Return all output names.
     */
    static std::vector<std::string> get_output_names(AST::Node::Ptr node);

    /**
     * @brief Return all inout nodes.
     */
    static AST::Port::ListPtr get_inout_nodes(AST::Node::Ptr node);

    /**
     * @brief Return all inout names.
     */
    static std::vector<std::string> get_inout_names(AST::Node::Ptr node);

    /**
     * @brief Return all input nodes.
     */
    static AST::Port::ListPtr get_input_nodes(AST::Node::Ptr node);

    /**
     * @brief Return all input names
     */
    static std::vector<std::string> get_input_names(AST::Node::Ptr node);

    /**
     * @brief Return all variables (excluding genvar) nodes.
     */
    static AST::Declaration::ListPtr get_variable_nodes(AST::Node::Ptr node);

    /**
     * @brief Return all variables (excluding genvar) names.
     */
    static std::vector<std::string> get_variable_names(AST::Node::Ptr node);

    /**
     * @brief Return all variable nodes that are not related to an IOPort.
     */
    static AST::Declaration::ListPtr get_variable_nodes_within_module(AST::Node::Ptr node);

    /**
     * @brief Return variable names that are not related to an IOPort.
     */
    static std::vector<std::string> get_variable_names_within_module(AST::Node::Ptr node);

    /**
     * @brief Return all instance nodes.
     */
    static AST::Instance::ListPtr get_instance_nodes(AST::Node::Ptr node);

    /**
     * @brief Return the interface type of an interface-typed port, or
     * nullptr when the port is not interface-typed.
     *
     * An interface port connects by aliasing (ADR-0008 §3): its actual is
     * never sliced nor buffered in an intermediate wire. This is the single
     * predicate for "is this port interface-typed".
     */
    static AST::InterfaceType::Ptr get_port_interface_type(const AST::Port::Ptr &port);
};

} // namespace Analysis
} // namespace Passes
} // namespace Veriparse

#endif
