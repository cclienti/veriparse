// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/AST/immediateassume.hpp>
#include <veriparse/AST/node_cast.hpp>
#include <veriparse/logger/logger.hpp>
#include <iostream>

namespace Veriparse
{
namespace AST
{

ImmediateAssume::ImmediateAssume(const std::string &filename, uint32_t line)
    : ImmediateAssertion(filename, line)
{
    set_node_type(NodeType::ImmediateAssume);
    set_node_categories({NodeType::ImmediateAssertion, NodeType::Node});
}

ImmediateAssume::ImmediateAssume(const Node::Ptr cond, const Node::Ptr pass_statement,
                                 const Node::Ptr fail_statement,
                                 const ImmediateAssertion::DeferralEnum &deferral,
                                 const std::string &filename, uint32_t line)
    : ImmediateAssertion(cond, pass_statement, fail_statement, deferral, filename, line)
{
    set_node_type(NodeType::ImmediateAssume);
    set_node_categories({NodeType::ImmediateAssertion, NodeType::Node});
}

ImmediateAssume &ImmediateAssume::operator=(const ImmediateAssume &rhs)
{
    Node::operator=(static_cast<const Node &>(rhs));
    set_deferral(rhs.get_deferral());
    return *this;
}

Node &ImmediateAssume::operator=(const Node &rhs)
{
    const ImmediateAssume &rhs_cast = static_cast<const ImmediateAssume &>(rhs);
    return static_cast<Node &>(operator=(rhs_cast));
}

bool ImmediateAssume::operator==(const ImmediateAssume &rhs) const
{
    if(Node::operator==(rhs) == false) {
        return false;
    }
    if(get_deferral() != rhs.get_deferral()) {
        return false;
    }
    return true;
}

bool ImmediateAssume::operator==(const Node &rhs) const
{
    const ImmediateAssume &rhs_cast = static_cast<const ImmediateAssume &>(rhs);
    return operator==(rhs_cast);
}

bool ImmediateAssume::operator!=(const ImmediateAssume &rhs) const { return !(operator==(rhs)); }

bool ImmediateAssume::operator!=(const Node &rhs) const { return !(operator==(rhs)); }

bool ImmediateAssume::remove(Node::Ptr node) { return replace(node, AST::Node::Ptr(nullptr)); }

bool ImmediateAssume::replace(Node::Ptr node, Node::Ptr new_node)
{
    bool found = false;
    if(get_cond()) {
        if(get_cond() == node) {
            if(found) {
                LOG_WARNING << *this << ", "
                            << "ImmediateAssume::replace matches multiple times (Node::cond)";
            }
            set_cond(new_node);
            found = true;
        }
    }
    if(get_pass_statement()) {
        if(get_pass_statement() == node) {
            if(found) {
                LOG_WARNING
                    << *this << ", "
                    << "ImmediateAssume::replace matches multiple times (Node::pass_statement)";
            }
            set_pass_statement(new_node);
            found = true;
        }
    }
    if(get_fail_statement()) {
        if(get_fail_statement() == node) {
            if(found) {
                LOG_WARNING
                    << *this << ", "
                    << "ImmediateAssume::replace matches multiple times (Node::fail_statement)";
            }
            set_fail_statement(new_node);
            found = true;
        }
    }
    return found;
}

bool ImmediateAssume::replace(Node::Ptr node, Node::ListPtr new_nodes)
{
    bool found = false;
    return found;
}

ImmediateAssume::ListPtr ImmediateAssume::clone_list(const ListPtr nodes)
{
    ListPtr list;
    if(nodes) {
        list = std::make_shared<List>();
        for(const Ptr &p : *nodes) {
            list->push_back(cast_to<ImmediateAssume>(p->clone()));
        }
    }
    return list;
}

std::vector<std::size_t> ImmediateAssume::get_children_layout(void) const
{
    std::vector<std::size_t> layout;
    layout.push_back(get_cond() ? 1 : 0);
    layout.push_back(get_pass_statement() ? 1 : 0);
    layout.push_back(get_fail_statement() ? 1 : 0);
    return layout;
}

Node::ListPtr ImmediateAssume::get_children(void) const
{
    Node::ListPtr list = std::make_shared<Node::List>();
    if(get_cond()) {
        list->push_back(std::static_pointer_cast<Node>(get_cond()));
    }
    if(get_pass_statement()) {
        list->push_back(std::static_pointer_cast<Node>(get_pass_statement()));
    }
    if(get_fail_statement()) {
        list->push_back(std::static_pointer_cast<Node>(get_fail_statement()));
    }
    return list;
}

void ImmediateAssume::clone_children(Node::Ptr new_node) const
{
    if(get_cond()) {
        cast_to<ImmediateAssume>(new_node)->set_cond(get_cond()->clone());
    }
    if(get_pass_statement()) {
        cast_to<ImmediateAssume>(new_node)->set_pass_statement(get_pass_statement()->clone());
    }
    if(get_fail_statement()) {
        cast_to<ImmediateAssume>(new_node)->set_fail_statement(get_fail_statement()->clone());
    }
}

Node::Ptr ImmediateAssume::alloc_same(void) const
{
    Ptr p(new ImmediateAssume);
    return p;
}

std::ostream &operator<<(std::ostream &os, const ImmediateAssume &p)
{
    os << "ImmediateAssume: {";
    if(!p.get_filename().empty()) {
        os << "filename: " << p.get_filename() << ", "
           << "line: " << p.get_line();
    }

    if(!p.get_filename().empty()) {
        os << ", ";
    }

    os << "deferral: " << p.get_deferral();
    os << "}";
    return os;
}

std::ostream &operator<<(std::ostream &os, const ImmediateAssume::Ptr p)
{
    if(p) {
        os << *p;
    } else {
        os << "ImmediateAssume: {nullptr}";
    }

    return os;
}

} // namespace AST
} // namespace Veriparse