// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_AST_SYSTEMCALL_HPP
#define VERIPARSE_AST_SYSTEMCALL_HPP

#include <veriparse/AST/node.hpp>

#include <list>
#include <string>
#include <cstdint>
#include <memory>
#include <iostream>
#include <type_traits>

namespace Veriparse
{
namespace AST
{

class SystemCall : public Node
{
public:
    using Ptr = typename NodePointers<SystemCall>::Ptr;
    using List = typename NodePointers<SystemCall>::List;
    using ListPtr = typename NodePointers<SystemCall>::ListPtr;
    using Node::operator=;
    using Node::operator==;
    using Node::operator!=;

    /**
     * Constructor, m_node_type is set to NodeType::SystemCall.
     */
    SystemCall(const std::string &filename = "", uint32_t line = 0);

    /**
     * Constructor, m_node_type is set to NodeType::SystemCall.
     */
    SystemCall(const Node::ListPtr args, const std::string &syscall,
               const std::string &filename = "", uint32_t line = 0);

    /**
     * Assignment operator, do not affect children.
     */
    virtual SystemCall &operator=(const SystemCall &rhs);

    /**
     * Assignment operator, do not affect children.
     */
    virtual Node &operator=(const Node &rhs) override;

    /**
     * Return true if the SystemCall nodes are the same, do not check children.
     */
    virtual bool operator==(const SystemCall &rhs) const;

    /**
     * Return true if the SystemCall nodes are the same, do not check children.
     */
    virtual bool operator==(const Node &rhs) const override;

    /**
     * Return true if the SystemCall nodes are the same, do not check children.
     */
    virtual bool operator!=(const SystemCall &rhs) const;

    /**
     * Return true if the SystemCall nodes are the same, do not check children.
     */
    virtual bool operator!=(const Node &rhs) const override;

    /**
     * Remove the given child.
     */
    virtual bool remove(Node::Ptr node) override;

    /**
     * Replace the given children node by the new node.
     */
    virtual bool replace(Node::Ptr node, Node::Ptr new_node) override;

    /**
     * Replace the given children node by the new nodes in the list.
     */
    virtual bool replace(Node::Ptr node, Node::ListPtr new_nodes) override;

    /**
     * Return the child args.
     */
    virtual Node::ListPtr get_args(void) const { return m_args; }

    /**
     * Change the child args.
     */
    virtual void set_args(Node::ListPtr args) { m_args = args; }

    /**
     * Return the property syscall.
     */
    virtual const std::string &get_syscall(void) const { return m_syscall; }

    /**
     * Change the property syscall.
     */
    virtual void set_syscall(const std::string &syscall) { m_syscall = syscall; }

    /**
     * Return the children list using the private children member
     * pointers.
     */
    virtual Node::ListPtr get_children(void) const override;

    /**
     * Return how many children each child member holds, in the order
     * get_children() lists them.
     */
    virtual std::vector<std::size_t> get_children_layout(void) const override;

    /**
     * Return a clone of the current List and of all children (recursive).
     */
    static ListPtr clone_list(const ListPtr nodes);

protected:
    /**
     * Clone the instance children and attach them to the
     * new_node. This method is called by Node::clone().
     */
    virtual void clone_children(Node::Ptr new_node) const override;

private:
    /**
     * Allocate a new node with the same node type than the current instance.
     */
    virtual Node::Ptr alloc_same(void) const override;

    Node::ListPtr m_args{};
    std::string m_syscall{};
};

std::ostream &operator<<(std::ostream &os, const SystemCall &p);
std::ostream &operator<<(std::ostream &os, const SystemCall::Ptr p);

} // namespace AST
} // namespace Veriparse

#endif