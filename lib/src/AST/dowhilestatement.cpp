// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/AST/dowhilestatement.hpp>
#include <veriparse/AST/node_cast.hpp>
#include <veriparse/logger/logger.hpp>
#include <iostream>

namespace Veriparse
{
namespace AST
{

DoWhileStatement::DoWhileStatement(const std::string &filename, uint32_t line)
    : Node(filename, line)
{
    set_node_type(NodeType::DoWhileStatement);
    set_node_categories({NodeType::Node});
}

DoWhileStatement::DoWhileStatement(const Node::Ptr statement, const Node::Ptr cond,
                                   const std::string &filename, uint32_t line)
    : Node(filename, line), m_statement(statement), m_cond(cond)
{
    set_node_type(NodeType::DoWhileStatement);
    set_node_categories({NodeType::Node});
}

DoWhileStatement &DoWhileStatement::operator=(const DoWhileStatement &rhs)
{
    Node::operator=(static_cast<const Node &>(rhs));
    return *this;
}

Node &DoWhileStatement::operator=(const Node &rhs)
{
    const DoWhileStatement &rhs_cast = static_cast<const DoWhileStatement &>(rhs);
    return static_cast<Node &>(operator=(rhs_cast));
}

bool DoWhileStatement::operator==(const DoWhileStatement &rhs) const
{
    if(Node::operator==(rhs) == false) {
        return false;
    }
    return true;
}

bool DoWhileStatement::operator==(const Node &rhs) const
{
    const DoWhileStatement &rhs_cast = static_cast<const DoWhileStatement &>(rhs);
    return operator==(rhs_cast);
}

bool DoWhileStatement::operator!=(const DoWhileStatement &rhs) const { return !(operator==(rhs)); }

bool DoWhileStatement::operator!=(const Node &rhs) const { return !(operator==(rhs)); }

bool DoWhileStatement::remove(Node::Ptr node) { return replace(node, AST::Node::Ptr(nullptr)); }

bool DoWhileStatement::replace(Node::Ptr node, Node::Ptr new_node)
{
    bool found = false;
    if(get_statement()) {
        if(get_statement() == node) {
            if(found) {
                LOG_WARNING << *this << ", "
                            << "DoWhileStatement::replace matches multiple times (Node::statement)";
            }
            set_statement(new_node);
            found = true;
        }
    }
    if(get_cond()) {
        if(get_cond() == node) {
            if(found) {
                LOG_WARNING << *this << ", "
                            << "DoWhileStatement::replace matches multiple times (Node::cond)";
            }
            set_cond(new_node);
            found = true;
        }
    }
    return found;
}

bool DoWhileStatement::replace(Node::Ptr node, Node::ListPtr new_nodes)
{
    bool found = false;
    return found;
}

DoWhileStatement::ListPtr DoWhileStatement::clone_list(const ListPtr nodes)
{
    ListPtr list;
    if(nodes) {
        list = std::make_shared<List>();
        for(const Ptr &p : *nodes) {
            list->push_back(cast_to<DoWhileStatement>(p->clone()));
        }
    }
    return list;
}

std::vector<std::size_t> DoWhileStatement::get_children_layout(void) const
{
    std::vector<std::size_t> layout;
    layout.push_back(get_statement() ? 1 : 0);
    layout.push_back(get_cond() ? 1 : 0);
    return layout;
}

Node::ListPtr DoWhileStatement::get_children(void) const
{
    Node::ListPtr list = std::make_shared<Node::List>();
    if(get_statement()) {
        list->push_back(std::static_pointer_cast<Node>(get_statement()));
    }
    if(get_cond()) {
        list->push_back(std::static_pointer_cast<Node>(get_cond()));
    }
    return list;
}

void DoWhileStatement::clone_children(Node::Ptr new_node) const
{
    if(get_statement()) {
        cast_to<DoWhileStatement>(new_node)->set_statement(get_statement()->clone());
    }
    if(get_cond()) {
        cast_to<DoWhileStatement>(new_node)->set_cond(get_cond()->clone());
    }
}

Node::Ptr DoWhileStatement::alloc_same(void) const
{
    Ptr p(new DoWhileStatement);
    return p;
}

std::ostream &operator<<(std::ostream &os, const DoWhileStatement &p)
{
    os << "DoWhileStatement: {";
    if(!p.get_filename().empty()) {
        os << "filename: " << p.get_filename() << ", "
           << "line: " << p.get_line();
    }
    os << "}";
    return os;
}

std::ostream &operator<<(std::ostream &os, const DoWhileStatement::Ptr p)
{
    if(p) {
        os << *p;
    } else {
        os << "DoWhileStatement: {nullptr}";
    }

    return os;
}

} // namespace AST
} // namespace Veriparse