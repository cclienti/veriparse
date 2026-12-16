// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_AST_DECLARATION_HPP
#define VERIPARSE_AST_DECLARATION_HPP

#include <veriparse/AST/node.hpp>
#include <veriparse/AST/datatype.hpp>
#include <veriparse/AST/dimension.hpp>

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

class Declaration : public Node
{
public:
    using Ptr = typename NodePointers<Declaration>::Ptr;
    using List = typename NodePointers<Declaration>::List;
    using ListPtr = typename NodePointers<Declaration>::ListPtr;
    using Node::operator=;
    using Node::operator==;
    using Node::operator!=;

    /**
     * Constructor, m_node_type is set to NodeType::Declaration.
     */
    Declaration(const std::string &filename = "", uint32_t line = 0);

    /**
     * Constructor, m_node_type is set to NodeType::Declaration.
     */
    Declaration(const DataType::Ptr type, const Dimension::ListPtr unpacked_dims,
                const std::string &name, const std::string &filename = "", uint32_t line = 0);

    /**
     * Assignment operator, do not affect children.
     */
    virtual Declaration &operator=(const Declaration &rhs);

    /**
     * Assignment operator, do not affect children.
     */
    virtual Node &operator=(const Node &rhs) override;

    /**
     * Return true if the Declaration nodes are the same, do not check children.
     */
    virtual bool operator==(const Declaration &rhs) const;

    /**
     * Return true if the Declaration nodes are the same, do not check children.
     */
    virtual bool operator==(const Node &rhs) const override;

    /**
     * Return true if the Declaration nodes are the same, do not check children.
     */
    virtual bool operator!=(const Declaration &rhs) const;

    /**
     * Return true if the Declaration nodes are the same, do not check children.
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
     * Return the child type.
     */
    virtual DataType::Ptr get_type(void) const { return m_type; }

    /**
     * Return the child unpacked_dims.
     */
    virtual Dimension::ListPtr get_unpacked_dims(void) const { return m_unpacked_dims; }

    /**
     * Change the child type.
     */
    virtual void set_type(DataType::Ptr type) { m_type = type; }

    /**
     * Change the child unpacked_dims.
     */
    virtual void set_unpacked_dims(Dimension::ListPtr unpacked_dims)
    {
        m_unpacked_dims = unpacked_dims;
    }

    /**
     * Return the property name.
     */
    virtual const std::string &get_name(void) const { return m_name; }

    /**
     * Change the property name.
     */
    virtual void set_name(const std::string &name) { m_name = name; }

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

    DataType::Ptr m_type{};
    Dimension::ListPtr m_unpacked_dims{};
    std::string m_name{};
};

std::ostream &operator<<(std::ostream &os, const Declaration &p);
std::ostream &operator<<(std::ostream &os, const Declaration::Ptr p);

} // namespace AST
} // namespace Veriparse

#endif