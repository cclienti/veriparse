// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/annotate_scope.hpp>
#include <veriparse/logger/logger.hpp>

// #include <algorithm>
// #include <iterator>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

AnnotateScope::AnnotateScope() : m_search("^.*$"), m_replace("$&") {}

AnnotateScope::AnnotateScope(const std::string &search, const std::string &replace)
    : m_search(search), m_replace(replace)
{
}

void AnnotateScope::set_name_adjuster(NameAdjuster adjust) { m_adjust = std::move(adjust); }

void AnnotateScope::set_search_replace(const std::string &search, const std::string &replace)
{
    m_search = search;
    m_replace = replace;
}

int AnnotateScope::process(AST::Node::Ptr node, AST::Node::Ptr parent)
{
    ReplaceDict replace_dict;

    if(get_scope_names(node, replace_dict)) {
        return 1;
    }

    if(annotate_names(node, replace_dict)) {
        return 1;
    }

    return 0;
}

int AnnotateScope::get_scope_names(const AST::Node::Ptr node, ReplaceDict &replace_dict)
{
    int rc = 0;

    if(!node) {
        LOG_ERROR << "Empty node found";
        return 1;
    }

    bool found_scope = false;
    std::string scope;

    if(node->is_node_type(AST::NodeType::Block)) {
        const auto &block = AST::cast_to<AST::Block>(node);
        scope = block->get_scope();
        if(scope.size()) {
            found_scope = true;
        }
    }

    if(found_scope) {
        const std::string renamed = std::regex_replace(scope, m_search, m_replace);
        replace_dict[scope] = m_adjust ? m_adjust(scope, renamed) : renamed;
    }

    const auto &children = node->get_children();
    for(const auto &child : *children) {
        rc |= get_scope_names(child, replace_dict);
    }

    return rc;
}

int AnnotateScope::annotate_names(AST::Node::Ptr node, ReplaceDict &replace_dict)
{
    int rc = 0;

    if(!node) {
        LOG_ERROR << "Empty node found";
        return 1;
    }

    if(node->is_node_type(AST::NodeType::Block)) {
        const auto &block = AST::cast_to<AST::Block>(node);
        const auto &scope = block->get_scope();
        if(scope.size()) {
            if(replace_dict.count(scope)) {
                const std::string &new_scope = replace_dict[scope];
                block->set_scope(new_scope);
            }
        }
    } else if(node->is_node_type(AST::NodeType::HierLabel)) {
        const auto &id_scope_label = AST::cast_to<AST::HierLabel>(node);
        const auto &scope = id_scope_label->get_name();
        if(scope.size()) {
            if(replace_dict.count(scope)) {
                const std::string &new_scope = replace_dict[scope];
                id_scope_label->set_name(new_scope);
            }
        }
    } else if(node->is_node_type(AST::NodeType::Disable)) {
        // `disable blk;` names the block too (IEEE 1800-2017 §9.6.2).
        const AST::Node::Ptr dest = AST::cast_to<AST::Disable>(node)->get_dest();
        if(dest && dest->is_node_type(AST::NodeType::Identifier)) {
            const auto &target = AST::cast_to<AST::Identifier>(dest);
            const auto renamed = replace_dict.find(target->get_name());
            if(renamed != replace_dict.end()) {
                target->set_name(renamed->second);
            }
        }
    }

    const auto &children = node->get_children();
    for(const auto &child : *children) {
        rc |= annotate_names(child, replace_dict);
    }

    return rc;
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
