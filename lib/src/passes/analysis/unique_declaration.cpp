// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/analysis/unique_declaration.hpp>
#include <veriparse/logger/logger.hpp>
#include <algorithm>
#include <sstream>

namespace Veriparse
{
namespace Passes
{
namespace Analysis
{

thread_local UniqueDeclaration::RandGen UniqueDeclaration::s_generator;

void UniqueDeclaration::seed(UniqueDeclaration::RandGen::result_type value)
{
    s_generator.seed(value);
}

int UniqueDeclaration::analyze(const AST::Node::Ptr &node, IdentifierSet &id_set)
{
    if(!node) {
        return 0;
    }

    if(node->is_node_type(AST::NodeType::Module)) {
        id_set.emplace(AST::cast_to<AST::Module>(node)->get_name());
    } else if(node->is_node_category(AST::NodeType::Block)) {
        id_set.emplace(AST::cast_to<AST::Block>(node)->get_scope());
    } else if(node->is_node_category(AST::NodeType::ParallelBlock)) {
        id_set.emplace(AST::cast_to<AST::ParallelBlock>(node)->get_scope());
    } else if(node->is_node_category(AST::NodeType::SingleStatement)) {
        id_set.emplace(AST::cast_to<AST::SingleStatement>(node)->get_scope());
    } else if(node->is_node_type(AST::NodeType::Task)) {
        id_set.emplace(AST::cast_to<AST::Task>(node)->get_name());
    } else if(node->is_node_type(AST::NodeType::Function)) {
        id_set.emplace(AST::cast_to<AST::Function>(node)->get_name());
    } else if(node->is_node_category(AST::NodeType::Instance)) {
        id_set.emplace(AST::cast_to<AST::Instance>(node)->get_name());
        id_set.emplace(AST::cast_to<AST::Instance>(node)->get_module());
    } else if(node->is_node_category(AST::NodeType::Port)) {
        id_set.emplace(AST::cast_to<AST::Port>(node)->get_name());
    } else if(node->is_node_type(AST::NodeType::Genvar)) {
        id_set.emplace(AST::cast_to<AST::Genvar>(node)->get_name());
    } else if(node->is_node_type(AST::NodeType::EnumItem)) {
        id_set.emplace(AST::cast_to<AST::EnumItem>(node)->get_name());
    } else if(node->is_node_type(AST::NodeType::NamedType)) {
        id_set.emplace(AST::cast_to<AST::NamedType>(node)->get_name());
    } else if(node->is_node_category(AST::NodeType::Declaration)) {
        id_set.emplace(AST::cast_to<AST::Declaration>(node)->get_name());
    } else if(node->is_node_category(AST::NodeType::Identifier)) {
        id_set.emplace(AST::cast_to<AST::Identifier>(node)->get_name());
    } else if(node->is_node_category(AST::NodeType::HierLabel)) {
        id_set.emplace(AST::cast_to<AST::HierLabel>(node)->get_name());
    } else if(node->is_node_category(AST::NodeType::Pragma)) {
        id_set.emplace(AST::cast_to<AST::Pragma>(node)->get_name());
    }

    // Everything below too: what a type, a subroutine or a path names can be
    // hidden by a new declaration as well as what a statement names.
    int ret = 0;
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        ret += analyze(child, id_set);
    }
    return ret;
}

bool UniqueDeclaration::identifier_declaration_exists(const std::string &identifier,
                                                      const IdentifierSet &id_set)
{
    return id_set.count(identifier) != 0;
}

std::string UniqueDeclaration::get_numbered_identifier(const std::string &identifier_basename,
                                                       IdentifierSet &id_set)
{
    if(id_set.insert(identifier_basename).second) {
        return identifier_basename;
    }
    return get_next_identifier(identifier_basename, id_set);
}

std::string UniqueDeclaration::get_next_identifier(const std::string &identifier_basename,
                                                   IdentifierSet &id_set)
{
    for(unsigned int ordinal = 0;; ++ordinal) {
        const std::string candidate = identifier_basename + "_" + std::to_string(ordinal);
        if(id_set.insert(candidate).second) {
            return candidate;
        }
    }
}

std::string UniqueDeclaration::get_unique_identifier(const std::string &identifier_basename,
                                                     IdentifierSet &id_set, std::size_t digits)
{
    if(!identifier_declaration_exists(identifier_basename, id_set)) {
        id_set.emplace(identifier_basename);
        return identifier_basename;
    }

    // std::uniform_int_distribution's output is implementation-defined; use
    // modulo on the raw engine output for portable reproducibility. The bias
    // from non-power-of-2 ranges is irrelevant for identifier generation.
    std::stringstream ss;

    do {
        ss.clear();
        ss.str("");

        ss << identifier_basename << "_";

        for(std::size_t i = 0; i < digits; i++) {
            ss << static_cast<char>(static_cast<int>(s_generator() % 26) + 97);
        }
    } while(identifier_declaration_exists(ss.str(), id_set));

    id_set.emplace(ss.str());

    return ss.str();
}

} // namespace Analysis
} // namespace Passes
} // namespace Veriparse
