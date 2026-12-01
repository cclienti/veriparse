// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/AST/unbasedunsizedconst.hpp>
#include <veriparse/AST/node_cast.hpp>
#include <veriparse/logger/logger.hpp>
#include <iostream>

namespace Veriparse
{
namespace AST
{

UnbasedUnsizedConst::UnbasedUnsizedConst(const std::string &filename, uint32_t line)
    : Constant(filename, line)
{
    set_node_type(NodeType::UnbasedUnsizedConst);
    set_node_categories({NodeType::Constant, NodeType::Node});
}

UnbasedUnsizedConst::UnbasedUnsizedConst(const ValueEnum &value, const std::string &filename,
                                         uint32_t line)
    : Constant(filename, line), m_value(value)
{
    set_node_type(NodeType::UnbasedUnsizedConst);
    set_node_categories({NodeType::Constant, NodeType::Node});
}

UnbasedUnsizedConst &UnbasedUnsizedConst::operator=(const UnbasedUnsizedConst &rhs)
{
    Node::operator=(static_cast<const Node &>(rhs));
    set_value(rhs.get_value());
    return *this;
}

Node &UnbasedUnsizedConst::operator=(const Node &rhs)
{
    const UnbasedUnsizedConst &rhs_cast = static_cast<const UnbasedUnsizedConst &>(rhs);
    return static_cast<Node &>(operator=(rhs_cast));
}

bool UnbasedUnsizedConst::operator==(const UnbasedUnsizedConst &rhs) const
{
    if(Node::operator==(rhs) == false) {
        return false;
    }
    if(get_value() != rhs.get_value()) {
        return false;
    }
    return true;
}

bool UnbasedUnsizedConst::operator==(const Node &rhs) const
{
    const UnbasedUnsizedConst &rhs_cast = static_cast<const UnbasedUnsizedConst &>(rhs);
    return operator==(rhs_cast);
}

bool UnbasedUnsizedConst::operator!=(const UnbasedUnsizedConst &rhs) const
{
    return !(operator==(rhs));
}

bool UnbasedUnsizedConst::operator!=(const Node &rhs) const { return !(operator==(rhs)); }

bool UnbasedUnsizedConst::remove(Node::Ptr node) { return replace(node, AST::Node::Ptr(nullptr)); }

bool UnbasedUnsizedConst::replace(Node::Ptr node, Node::Ptr new_node)
{
    bool found = false;
    return found;
}

bool UnbasedUnsizedConst::replace(Node::Ptr node, Node::ListPtr new_nodes)
{
    bool found = false;
    return found;
}

UnbasedUnsizedConst::ListPtr UnbasedUnsizedConst::clone_list(const ListPtr nodes)
{
    ListPtr list;
    if(nodes) {
        list = std::make_shared<List>();
        for(const Ptr &p : *nodes) {
            list->push_back(cast_to<UnbasedUnsizedConst>(p->clone()));
        }
    }
    return list;
}

Node::ListPtr UnbasedUnsizedConst::get_children(void) const
{
    Node::ListPtr list = std::make_shared<Node::List>();
    return list;
}

void UnbasedUnsizedConst::clone_children(Node::Ptr new_node) const {}

Node::Ptr UnbasedUnsizedConst::alloc_same(void) const
{
    Ptr p(new UnbasedUnsizedConst);
    return p;
}

std::ostream &operator<<(std::ostream &os, const UnbasedUnsizedConst &p)
{
    os << "UnbasedUnsizedConst: {";
    if(!p.get_filename().empty()) {
        os << "filename: " << p.get_filename() << ", "
           << "line: " << p.get_line();
    }

    if(!p.get_filename().empty()) {
        os << ", ";
    }

    os << "value: " << p.get_value();
    os << "}";
    return os;
}

std::ostream &operator<<(std::ostream &os, const UnbasedUnsizedConst::Ptr p)
{
    if(p) {
        os << *p;
    } else {
        os << "UnbasedUnsizedConst: {nullptr}";
    }

    return os;
}

std::ostream &operator<<(std::ostream &os, const UnbasedUnsizedConst::ValueEnum p)
{
    switch(p) {
    case UnbasedUnsizedConst::ValueEnum::ZERO:
        os << "ZERO";
        break;
    case UnbasedUnsizedConst::ValueEnum::ONE:
        os << "ONE";
        break;
    case UnbasedUnsizedConst::ValueEnum::X:
        os << "X";
        break;
    case UnbasedUnsizedConst::ValueEnum::Z:
        os << "Z";
        break;
    default:
        break;
    }
    return os;
}

} // namespace AST
} // namespace Veriparse