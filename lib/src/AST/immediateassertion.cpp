// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/AST/immediateassertion.hpp>
#include <veriparse/AST/node_cast.hpp>
#include <veriparse/logger/logger.hpp>
#include <iostream>

namespace Veriparse
{
namespace AST
{

ImmediateAssertion::ImmediateAssertion(const std::string &filename, uint32_t line)
    : Node(filename, line)
{
    set_node_type(NodeType::ImmediateAssertion);
    set_node_categories({NodeType::Node});
}

ImmediateAssertion::ImmediateAssertion(const Node::Ptr cond, const Node::Ptr pass_statement,
                                       const Node::Ptr fail_statement, const DeferralEnum &deferral,
                                       const std::string &filename, uint32_t line)
    : Node(filename, line), m_cond(cond), m_pass_statement(pass_statement),
      m_fail_statement(fail_statement), m_deferral(deferral)
{
    set_node_type(NodeType::ImmediateAssertion);
    set_node_categories({NodeType::Node});
}

ImmediateAssertion &ImmediateAssertion::operator=(const ImmediateAssertion &rhs)
{
    Node::operator=(static_cast<const Node &>(rhs));
    set_deferral(rhs.get_deferral());
    return *this;
}

Node &ImmediateAssertion::operator=(const Node &rhs)
{
    const ImmediateAssertion &rhs_cast = static_cast<const ImmediateAssertion &>(rhs);
    return static_cast<Node &>(operator=(rhs_cast));
}

bool ImmediateAssertion::operator==(const ImmediateAssertion &rhs) const
{
    if(Node::operator==(rhs) == false) {
        return false;
    }
    if(get_deferral() != rhs.get_deferral()) {
        return false;
    }
    return true;
}

bool ImmediateAssertion::operator==(const Node &rhs) const
{
    const ImmediateAssertion &rhs_cast = static_cast<const ImmediateAssertion &>(rhs);
    return operator==(rhs_cast);
}

bool ImmediateAssertion::operator!=(const ImmediateAssertion &rhs) const
{
    return !(operator==(rhs));
}

bool ImmediateAssertion::operator!=(const Node &rhs) const { return !(operator==(rhs)); }

bool ImmediateAssertion::remove(Node::Ptr node) { return replace(node, AST::Node::Ptr(nullptr)); }

bool ImmediateAssertion::replace(Node::Ptr node, Node::Ptr new_node)
{
    bool found = false;
    if(get_cond()) {
        if(get_cond() == node) {
            if(found) {
                LOG_WARNING << *this << ", "
                            << "ImmediateAssertion::replace matches multiple times (Node::cond)";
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
                    << "ImmediateAssertion::replace matches multiple times (Node::pass_statement)";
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
                    << "ImmediateAssertion::replace matches multiple times (Node::fail_statement)";
            }
            set_fail_statement(new_node);
            found = true;
        }
    }
    return found;
}

bool ImmediateAssertion::replace(Node::Ptr node, Node::ListPtr new_nodes)
{
    bool found = false;
    return found;
}

ImmediateAssertion::ListPtr ImmediateAssertion::clone_list(const ListPtr nodes)
{
    ListPtr list;
    if(nodes) {
        list = std::make_shared<List>();
        for(const Ptr &p : *nodes) {
            list->push_back(cast_to<ImmediateAssertion>(p->clone()));
        }
    }
    return list;
}

std::vector<std::size_t> ImmediateAssertion::get_children_layout(void) const
{
    std::vector<std::size_t> layout;
    layout.push_back(get_cond() ? 1 : 0);
    layout.push_back(get_pass_statement() ? 1 : 0);
    layout.push_back(get_fail_statement() ? 1 : 0);
    return layout;
}

Node::ListPtr ImmediateAssertion::get_children(void) const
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

void ImmediateAssertion::clone_children(Node::Ptr new_node) const
{
    if(get_cond()) {
        cast_to<ImmediateAssertion>(new_node)->set_cond(get_cond()->clone());
    }
    if(get_pass_statement()) {
        cast_to<ImmediateAssertion>(new_node)->set_pass_statement(get_pass_statement()->clone());
    }
    if(get_fail_statement()) {
        cast_to<ImmediateAssertion>(new_node)->set_fail_statement(get_fail_statement()->clone());
    }
}

Node::Ptr ImmediateAssertion::alloc_same(void) const
{
    Ptr p(new ImmediateAssertion);
    return p;
}

std::ostream &operator<<(std::ostream &os, const ImmediateAssertion &p)
{
    os << "ImmediateAssertion: {";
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

std::ostream &operator<<(std::ostream &os, const ImmediateAssertion::Ptr p)
{
    if(p) {
        os << *p;
    } else {
        os << "ImmediateAssertion: {nullptr}";
    }

    return os;
}

std::ostream &operator<<(std::ostream &os, const ImmediateAssertion::DeferralEnum p)
{
    switch(p) {
    case ImmediateAssertion::DeferralEnum::NONE:
        os << "NONE";
        break;
    case ImmediateAssertion::DeferralEnum::OBSERVED:
        os << "OBSERVED";
        break;
    case ImmediateAssertion::DeferralEnum::FINAL:
        os << "FINAL";
        break;
    default:
        break;
    }
    return os;
}

} // namespace AST
} // namespace Veriparse