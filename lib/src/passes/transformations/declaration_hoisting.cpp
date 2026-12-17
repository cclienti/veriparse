// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/declaration_hoisting.hpp>
#include <veriparse/passes/analysis/module.hpp>
#include <veriparse/logger/logger.hpp>

#include <algorithm>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

namespace
{

bool is_declaration(const AST::Node::Ptr &item)
{
    if(item->is_node_type(AST::NodeType::Pragmalist)) {
        const auto &held = AST::cast_to<AST::Pragmalist>(item)->get_statements();
        return held && !held->empty() && std::all_of(held->begin(), held->end(), is_declaration);
    }
    return item->is_node_category(AST::NodeType::Declaration) ||
           item->is_node_type(AST::NodeType::Port) || item->is_node_type(AST::NodeType::Genvar);
}

AST::Node::Ptr take_initial_value(const AST::Var::Ptr &var)
{
    auto target = std::make_shared<AST::Identifier>(var->get_filename(), var->get_line());
    target->set_name(var->get_name());
    auto left = std::make_shared<AST::Lvalue>(var->get_filename(), var->get_line());
    left->set_var(target);
    auto assign = std::make_shared<AST::BlockingSubstitution>(var->get_filename(), var->get_line());
    assign->set_left(left);
    assign->set_right(var->get_init());
    var->set_init(nullptr);
    var->set_is_const(false);
    return assign;
}

} // namespace

void DeclarationHoisting::hoist(const AST::Node::ListPtr &items) const
{
    if(!items) {
        return;
    }
    if(m_marked && m_entry_values) {
        split_initial_values(items);
    }
    const auto head = std::find_if(items->begin(), items->end(), [](const AST::Node::Ptr &item) {
        return item && !is_declaration(item);
    });
    for(auto it = head; it != items->end();) {
        if(!*it || !is_declaration(*it)) {
            ++it;
            continue;
        }
        const AST::Node::Ptr declaration = *it;
        LOG_DEBUG_N(declaration) << "moving a declaration to the head of its block";
        const AST::Node::ListPtr held =
            declaration->is_node_type(AST::NodeType::Pragmalist)
                ? AST::cast_to<AST::Pragmalist>(declaration)->get_statements()
                : nullptr;
        const auto take = [this, &items, &it](const AST::Node::Ptr &node) {
            if(!node->is_node_type(AST::NodeType::Var)) {
                return;
            }
            const auto &var = AST::cast_to<AST::Var>(node);
            const bool automatic = var->get_lifetime() == AST::Var::LifetimeEnum::NONE
                                       ? m_automatic
                                       : var->get_lifetime() == AST::Var::LifetimeEnum::AUTOMATIC;
            if(var->get_init() && automatic) {
                items->insert(it, take_initial_value(var));
            }
        };
        if(held) {
            std::for_each(held->begin(), held->end(), take);
        } else {
            take(declaration);
        }
        items->insert(head, declaration);
        it = items->erase(it);
    }
}

void DeclarationHoisting::split_initial_values(const AST::Node::ListPtr &items) const
{
    const auto takes_value = [](const AST::Node::Ptr &item) {
        return item && item->is_node_type(AST::NodeType::Var) &&
               AST::cast_to<AST::Var>(item)->get_init() &&
               AST::cast_to<AST::Var>(item)->get_lifetime() != AST::Var::LifetimeEnum::STATIC;
    };
    // An initial value may read a variable declared before: all of them
    // become assignments as soon as one has to.
    if(std::none_of(items->begin(), items->end(), [&](const AST::Node::Ptr &item) {
           return takes_value(item) &&
                  AST::cast_to<AST::Var>(item)->get_lifetime() == AST::Var::LifetimeEnum::NONE;
       })) {
        return;
    }
    for(auto it = items->begin(); it != items->end(); ++it) {
        if(takes_value(*it)) {
            it = items->insert(std::next(it), take_initial_value(AST::cast_to<AST::Var>(*it)));
        }
    }
}

int DeclarationHoisting::process(AST::Node::Ptr node, AST::Node::Ptr parent)
{
    if(!node) {
        return 0;
    }
    const bool procedural = m_procedural;
    const bool automatic = m_automatic;
    const bool marked = m_marked;
    switch(node->get_node_type()) {
    case AST::NodeType::Module:
        m_automatic =
            AST::cast_to<AST::Module>(node)->get_lifetime() == AST::Module::LifetimeEnum::AUTOMATIC;
        break;
    case AST::NodeType::Initial:
    case AST::NodeType::Always:
    case AST::NodeType::AlwaysFF:
    case AST::NodeType::AlwaysComb:
    case AST::NodeType::AlwaysLatch:
        m_procedural = true;
        m_marked =
            node->is_node_type(AST::NodeType::Initial) && Analysis::Module::is_fsm_mark(parent);
        m_automatic = m_automatic || m_marked;
        break;
    case AST::NodeType::Function: {
        const auto &function = AST::cast_to<AST::Function>(node);
        m_procedural = true;
        if(function->get_lifetime() != AST::Function::LifetimeEnum::NONE) {
            m_automatic = function->get_lifetime() == AST::Function::LifetimeEnum::AUTOMATIC;
        }
        hoist(function->get_statements());
        break;
    }
    case AST::NodeType::Task: {
        const auto &task = AST::cast_to<AST::Task>(node);
        m_procedural = true;
        if(task->get_lifetime() != AST::Task::LifetimeEnum::NONE) {
            m_automatic = task->get_lifetime() == AST::Task::LifetimeEnum::AUTOMATIC;
        }
        hoist(task->get_statements());
        break;
    }
    case AST::NodeType::Block:
        if(m_procedural) {
            hoist(AST::cast_to<AST::Block>(node)->get_statements());
        }
        break;
    case AST::NodeType::ParallelBlock:
        if(m_procedural) {
            hoist(AST::cast_to<AST::ParallelBlock>(node)->get_statements());
        }
        break;
    default:
        break;
    }
    const int ret = recurse_in_childs(node);
    m_procedural = procedural;
    m_automatic = automatic;
    m_marked = marked;
    return ret;
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
