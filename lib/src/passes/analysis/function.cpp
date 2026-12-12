// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/analysis/declaration_helpers.hpp>
#include <veriparse/passes/analysis/function.hpp>
#include <veriparse/passes/analysis/lvalue.hpp>
#include <veriparse/logger/logger.hpp>
#include <veriparse/AST/nodes.hpp>
#include <set>
#include <string>

namespace Veriparse
{
namespace Passes
{
namespace Analysis
{

AST::Arg::ListPtr Function::get_ioport_nodes(AST::Node::Ptr node) { return get_iodir_nodes(node); }

AST::Arg::ListPtr Function::get_iodir_nodes(AST::Node::Ptr node)
{
    AST::Arg::ListPtr list = std::make_shared<AST::Arg::List>();
    get_node_list<AST::Arg>(node, AST::NodeType::Arg, list);
    return list;
}

std::vector<std::string> Function::get_iodir_names(AST::Node::Ptr node)
{
    AST::Arg::ListPtr iodirs = get_iodir_nodes(node);
    return get_property_in_list<std::string, AST::Arg>(
        iodirs, [](AST::Arg::Ptr n) { return n->get_name(); });
}

AST::Declaration::ListPtr Function::get_variable_nodes(AST::Node::Ptr node)
{
    // A function's local variables are the Var/Net declared in its body — NOT its
    // arguments (those are Arg, via get_iodir_nodes) and NOT its return type.
    AST::Declaration::ListPtr list = std::make_shared<AST::Declaration::List>();

    auto collect = [&](AST::Node::Ptr root) {
        AST::Declaration::ListPtr decls = std::make_shared<AST::Declaration::List>();
        get_node_list_by_category<AST::Declaration>(root, AST::NodeType::Declaration, decls);
        for(const AST::Declaration::Ptr &d : *decls) {
            if(is_declared_signal(d)) {
                list->push_back(d);
            }
        }
    };

    if(node && node->is_node_type(AST::NodeType::Function)) {
        const auto func = AST::cast_to<AST::Function>(node);
        if(func->get_statements()) {
            for(const AST::Node::Ptr &s : *func->get_statements()) {
                collect(s);
            }
        }
    } else {
        collect(node);
    }

    return list;
}

std::vector<std::string> Function::get_variable_names(AST::Node::Ptr node)
{
    AST::Declaration::ListPtr variables = get_variable_nodes(node);
    return get_property_in_list<std::string, AST::Declaration>(
        variables, [](AST::Declaration::Ptr n) { return n->get_name(); });
}

bool Function::is_like_automatic(const AST::Function::Ptr &node)
{
    // §13.3.1: "Specific local variables can be declared ... as static within
    // an automatic task" — such a local keeps its value between calls, so the
    // subroutine is stateful whatever its own lifetime says, and evaluating a
    // call as if the frame were fresh would be wrong.
    // Bind the list before iterating: `*get_variable_nodes(node)` in the
    // range expression would let the returned shared_ptr die at the end of
    // the full-expression, leaving the loop walking freed memory.
    const AST::Declaration::ListPtr locals = Function::get_variable_nodes(node);
    for(const auto &var : *locals) {
        if(var->is_node_type(AST::NodeType::Var) &&
           AST::cast_to<AST::Var>(var)->get_lifetime() == AST::Var::LifetimeEnum::STATIC) {
            return false;
        }
    }

    // A function evaluated in place of its call has inputs only: nothing is
    // written back to the caller (IEEE 1800-2017 §13.4.3).
    const auto iodirs = Function::get_iodir_nodes(node);
    for(const auto &io : *iodirs) {
        if(io->get_direction() != AST::Arg::DirectionEnum::INPUT) {
            return false;
        }
    }

    // Nor is a variable of the module written: the body assigns its own
    // names only, the name of the function among them.
    std::set<std::string> own{node->get_name()};
    for(const auto &io : *iodirs) {
        own.insert(io->get_name());
    }
    for(const auto &var : *locals) {
        own.insert(var->get_name());
    }
    // Arguments declared in the body are ports among its statements.
    if(node->get_statements()) {
        for(const auto &stmt : *node->get_statements()) {
            if(stmt->is_node_type(AST::NodeType::Port)) {
                const auto &port = AST::cast_to<AST::Port>(stmt);
                own.insert(port->get_name());
                if(port->get_decl()) {
                    own.insert(port->get_decl()->get_name());
                }
            }
        }
    }
    const AST::Lvalue::ListPtr lvalues = std::make_shared<AST::Lvalue::List>();
    get_node_list<AST::Lvalue>(AST::to_node(node), AST::NodeType::Lvalue, lvalues);
    for(const auto &lvalue : *lvalues) {
        for(const auto &name : Lvalue::get_lvalue_names(lvalue)) {
            if(own.count(name) == 0) {
                return false;
            }
        }
    }

    if(node->get_lifetime() == AST::Function::LifetimeEnum::AUTOMATIC) {
        return true;
    }

    // A static function keeps its variables from one call to the next. A call
    // still computes what a fresh frame computes when it writes every variable
    // before reading it, which the interpreter checks as it runs the body: an
    // unwritten variable has no value there, and the call is left as it is.
    // What cannot be checked that way is refused here: a variable that starts
    // from an initial value given once.
    for(const auto &var : *locals) {
        if(var->is_node_type(AST::NodeType::Var) && AST::cast_to<AST::Var>(var)->get_init()) {
            return false;
        }
    }

    return true;
}

} // namespace Analysis
} // namespace Passes
} // namespace Veriparse
