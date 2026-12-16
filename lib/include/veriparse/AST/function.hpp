// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_AST_FUNCTION_HPP
#define VERIPARSE_AST_FUNCTION_HPP

#include <veriparse/AST/node.hpp>
#include <veriparse/AST/arg.hpp>
#include <veriparse/AST/datatype.hpp>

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

class Function : public Node
{
public:
    using Ptr = typename NodePointers<Function>::Ptr;
    using List = typename NodePointers<Function>::List;
    using ListPtr = typename NodePointers<Function>::ListPtr;
    using Node::operator=;
    using Node::operator==;
    using Node::operator!=;

    enum class LifetimeEnum
    {
        NONE,
        AUTOMATIC,
        STATIC
    };

    /**
     * Constructor, m_node_type is set to NodeType::Function.
     */
    Function(const std::string &filename = "", uint32_t line = 0);

    /**
     * Constructor, m_node_type is set to NodeType::Function.
     */
    Function(const DataType::Ptr return_type, const Arg::ListPtr args,
             const Node::ListPtr statements, const std::string &name, const LifetimeEnum &lifetime,
             const std::string &filename = "", uint32_t line = 0);

    /**
     * Assignment operator, do not affect children.
     */
    virtual Function &operator=(const Function &rhs);

    /**
     * Assignment operator, do not affect children.
     */
    virtual Node &operator=(const Node &rhs) override;

    /**
     * Return true if the Function nodes are the same, do not check children.
     */
    virtual bool operator==(const Function &rhs) const;

    /**
     * Return true if the Function nodes are the same, do not check children.
     */
    virtual bool operator==(const Node &rhs) const override;

    /**
     * Return true if the Function nodes are the same, do not check children.
     */
    virtual bool operator!=(const Function &rhs) const;

    /**
     * Return true if the Function nodes are the same, do not check children.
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
     * Return the child return_type.
     */
    virtual DataType::Ptr get_return_type(void) const { return m_return_type; }

    /**
     * Return the child args.
     */
    virtual Arg::ListPtr get_args(void) const { return m_args; }

    /**
     * Return the child statements.
     */
    virtual Node::ListPtr get_statements(void) const { return m_statements; }

    /**
     * Change the child return_type.
     */
    virtual void set_return_type(DataType::Ptr return_type) { m_return_type = return_type; }

    /**
     * Change the child args.
     */
    virtual void set_args(Arg::ListPtr args) { m_args = args; }

    /**
     * Change the child statements.
     */
    virtual void set_statements(Node::ListPtr statements) { m_statements = statements; }

    /**
     * Return the property name.
     */
    virtual const std::string &get_name(void) const { return m_name; }

    /**
     * Return the property lifetime.
     */
    virtual const LifetimeEnum &get_lifetime(void) const { return m_lifetime; }

    /**
     * Change the property name.
     */
    virtual void set_name(const std::string &name) { m_name = name; }

    /**
     * Change the property lifetime.
     */
    virtual void set_lifetime(const LifetimeEnum &lifetime) { m_lifetime = lifetime; }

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

    DataType::Ptr m_return_type{};
    Arg::ListPtr m_args{};
    Node::ListPtr m_statements{};
    std::string m_name{};
    LifetimeEnum m_lifetime{};
};

std::ostream &operator<<(std::ostream &os, const Function &p);
std::ostream &operator<<(std::ostream &os, const Function::Ptr p);

std::ostream &operator<<(std::ostream &os, const Function::LifetimeEnum p);

} // namespace AST
} // namespace Veriparse

#endif