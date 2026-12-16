// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/AST/prioritycasestatement.hpp>
#include <veriparse/AST/node_cast.hpp>
#include <veriparse/logger/logger.hpp>
#include <iostream>

namespace Veriparse
{
namespace AST
{

PriorityCaseStatement::PriorityCaseStatement(const std::string &filename, uint32_t line)
    : CaseStatement(filename, line)
{
    set_node_type(NodeType::PriorityCaseStatement);
    set_node_categories({NodeType::CaseStatement, NodeType::Node});
}

PriorityCaseStatement::PriorityCaseStatement(const Node::Ptr comp, const Case::ListPtr caselist,
                                             const std::string &filename, uint32_t line)
    : CaseStatement(comp, caselist, filename, line)
{
    set_node_type(NodeType::PriorityCaseStatement);
    set_node_categories({NodeType::CaseStatement, NodeType::Node});
}

PriorityCaseStatement &PriorityCaseStatement::operator=(const PriorityCaseStatement &rhs)
{
    Node::operator=(static_cast<const Node &>(rhs));
    return *this;
}

Node &PriorityCaseStatement::operator=(const Node &rhs)
{
    const PriorityCaseStatement &rhs_cast = static_cast<const PriorityCaseStatement &>(rhs);
    return static_cast<Node &>(operator=(rhs_cast));
}

bool PriorityCaseStatement::operator==(const PriorityCaseStatement &rhs) const
{
    if(Node::operator==(rhs) == false) {
        return false;
    }
    return true;
}

bool PriorityCaseStatement::operator==(const Node &rhs) const
{
    const PriorityCaseStatement &rhs_cast = static_cast<const PriorityCaseStatement &>(rhs);
    return operator==(rhs_cast);
}

bool PriorityCaseStatement::operator!=(const PriorityCaseStatement &rhs) const
{
    return !(operator==(rhs));
}

bool PriorityCaseStatement::operator!=(const Node &rhs) const { return !(operator==(rhs)); }

bool PriorityCaseStatement::remove(Node::Ptr node)
{
    return replace(node, AST::Node::Ptr(nullptr));
}

bool PriorityCaseStatement::replace(Node::Ptr node, Node::Ptr new_node)
{
    bool found = false;
    if(get_comp()) {
        if(get_comp() == node) {
            if(found) {
                LOG_WARNING << *this << ", "
                            << "PriorityCaseStatement::replace matches multiple times (Node::comp)";
            }
            set_comp(new_node);
            found = true;
        }
    }
    if(get_caselist()) {
        Case::ListPtr new_list = std::make_shared<Case::List>();
        for(const Case::Ptr &lnode : *get_caselist()) {
            if(lnode) {
                if(lnode != node) {
                    new_list->push_back(lnode);
                } else {
                    if(found) {
                        LOG_WARNING << *this << ", "
                                    << "PriorityCaseStatement::replace matches multiple times "
                                       "(list(Case)::caselist)";
                    }
                    if(new_node) {
                        new_list->push_back(cast_to<Case>(new_node));
                    }
                    found = true;
                }
            } else {
                LOG_WARNING << *this << ", "
                            << "found an empty node during PriorityCaseStatement::replace "
                            << "of children list(Case)::caselist";
            }
        }
        if(new_list->size() != 0) {
            set_caselist(new_list);
        } else {
            set_caselist(nullptr);
        }
    }
    return found;
}

bool PriorityCaseStatement::replace(Node::Ptr node, Node::ListPtr new_nodes)
{
    bool found = false;
    if(get_caselist()) {
        Case::ListPtr new_list = std::make_shared<Case::List>();
        for(const Case::Ptr &lnode : *get_caselist()) {
            if(lnode) {
                if(lnode != node) {
                    new_list->push_back(lnode);
                } else {
                    if(found) {
                        LOG_WARNING << *this << ", "
                                    << "PriorityCaseStatement::replace matches multiple times "
                                       "(list(Case)::caselist)";
                    }
                    if(new_nodes) {
                        for(const Node::Ptr &n : *new_nodes) {
                            new_list->push_back(cast_to<Case>(n));
                        }
                    }
                    found = true;
                }
            } else {
                LOG_WARNING << *this << ", "
                            << "found an empty node during PriorityCaseStatement::replace "
                            << "of children list(Case)::caselist";
            }
        }
        if(new_list->size() != 0) {
            set_caselist(new_list);
        } else {
            set_caselist(nullptr);
        }
    }
    return found;
}

PriorityCaseStatement::ListPtr PriorityCaseStatement::clone_list(const ListPtr nodes)
{
    ListPtr list;
    if(nodes) {
        list = std::make_shared<List>();
        for(const Ptr &p : *nodes) {
            list->push_back(cast_to<PriorityCaseStatement>(p->clone()));
        }
    }
    return list;
}

std::vector<std::size_t> PriorityCaseStatement::get_children_layout(void) const
{
    std::vector<std::size_t> layout;
    layout.push_back(get_comp() ? 1 : 0);
    layout.push_back(0);
    if(get_caselist()) {
        for(const Case::Ptr &node : *get_caselist()) {
            layout.back() += node ? 1 : 0;
        }
    }
    return layout;
}

Node::ListPtr PriorityCaseStatement::get_children(void) const
{
    Node::ListPtr list = std::make_shared<Node::List>();
    if(get_comp()) {
        list->push_back(std::static_pointer_cast<Node>(get_comp()));
    }
    if(get_caselist()) {
        for(const Case::Ptr &node : *get_caselist()) {
            if(node) {
                list->push_back(std::static_pointer_cast<Node>(node));
            }
        }
    }
    return list;
}

void PriorityCaseStatement::clone_children(Node::Ptr new_node) const
{
    if(get_comp()) {
        cast_to<PriorityCaseStatement>(new_node)->set_comp(get_comp()->clone());
    }
    cast_to<PriorityCaseStatement>(new_node)->set_caselist(Case::clone_list(get_caselist()));
}

Node::Ptr PriorityCaseStatement::alloc_same(void) const
{
    Ptr p(new PriorityCaseStatement);
    return p;
}

std::ostream &operator<<(std::ostream &os, const PriorityCaseStatement &p)
{
    os << "PriorityCaseStatement: {";
    if(!p.get_filename().empty()) {
        os << "filename: " << p.get_filename() << ", "
           << "line: " << p.get_line();
    }
    os << "}";
    return os;
}

std::ostream &operator<<(std::ostream &os, const PriorityCaseStatement::Ptr p)
{
    if(p) {
        os << *p;
    } else {
        os << "PriorityCaseStatement: {nullptr}";
    }

    return os;
}

} // namespace AST
} // namespace Veriparse