// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/subroutine_port_normalizer.hpp>
#include <veriparse/logger/logger.hpp>

#include <map>
#include <string>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

namespace
{

std::string port_name(const AST::Port::Ptr &port)
{
    if(!port->get_name().empty()) {
        return port->get_name();
    }
    return port->get_decl() ? port->get_decl()->get_name() : std::string();
}

AST::Arg::DirectionEnum arg_direction(AST::Port::DirectionEnum direction)
{
    switch(direction) {
    case AST::Port::DirectionEnum::OUTPUT:
        return AST::Arg::DirectionEnum::OUTPUT;
    case AST::Port::DirectionEnum::INOUT:
        return AST::Arg::DirectionEnum::INOUT;
    case AST::Port::DirectionEnum::REF:
        return AST::Arg::DirectionEnum::REF;
    case AST::Port::DirectionEnum::CONST_REF:
        return AST::Arg::DirectionEnum::CONST_REF;
    default:
        return AST::Arg::DirectionEnum::INPUT;
    }
}

bool is_body_argument(const AST::Node::Ptr &stmt)
{
    return stmt && stmt->is_node_type(AST::NodeType::Port) &&
           AST::cast_to<AST::Port>(stmt)->get_direction() != AST::Port::DirectionEnum::NONE;
}

/// The argument list made of the direction declarations of @p statements,
/// which lose them; null when there is none.
AST::Arg::ListPtr take_body_arguments(const AST::Node::ListPtr &statements)
{
    if(!statements) {
        return nullptr;
    }
    const auto &args = std::make_shared<AST::Arg::List>();
    std::map<std::string, AST::Arg::Ptr> by_name;
    for(auto it = statements->begin(); it != statements->end();) {
        if(!is_body_argument(*it)) {
            ++it;
            continue;
        }
        const auto &port = AST::cast_to<AST::Port>(*it);
        const auto &arg = std::make_shared<AST::Arg>(port->get_filename(), port->get_line());
        arg->set_name(port_name(port));
        arg->set_direction(arg_direction(port->get_direction()));
        if(port->get_decl()) {
            arg->set_type(port->get_decl()->get_type());
            arg->set_unpacked_dims(port->get_decl()->get_unpacked_dims());
        }
        by_name[arg->get_name()] = arg;
        args->push_back(arg);
        it = statements->erase(it);
    }
    if(args->empty()) {
        return nullptr;
    }
    // `output [3:0] o; reg [3:0] o;`: the second declaration is the type
    // of the argument.
    for(auto it = statements->begin(); it != statements->end();) {
        const auto &stmt = *it;
        if(stmt &&
           (stmt->is_node_type(AST::NodeType::Var) || stmt->is_node_category(AST::NodeType::Net))) {
            const auto &decl = AST::cast_to<AST::Declaration>(stmt);
            const auto found = by_name.find(decl->get_name());
            if(found != by_name.end()) {
                found->second->set_type(decl->get_type());
                found->second->set_unpacked_dims(decl->get_unpacked_dims());
                it = statements->erase(it);
                continue;
            }
        }
        ++it;
    }
    return args;
}

template <typename Subroutine> void normalize(const std::shared_ptr<Subroutine> &subroutine)
{
    if(subroutine->get_args() && !subroutine->get_args()->empty()) {
        return;
    }
    const auto &args = take_body_arguments(subroutine->get_statements());
    if(args) {
        subroutine->set_args(args);
    }
}

} // namespace

int SubroutinePortNormalizer::process(AST::Node::Ptr node, AST::Node::Ptr parent)
{
    if(!node) {
        return 0;
    }
    if(node->is_node_type(AST::NodeType::Task)) {
        normalize(AST::cast_to<AST::Task>(node));
    } else if(node->is_node_type(AST::NodeType::Function)) {
        normalize(AST::cast_to<AST::Function>(node));
    }
    return recurse_in_childs(node);
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
