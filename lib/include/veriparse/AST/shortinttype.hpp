// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_AST_SHORTINTTYPE_HPP
#define VERIPARSE_AST_SHORTINTTYPE_HPP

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

class ShortintType : public DataType
{
public:
    using Ptr = typename NodePointers<ShortintType>::Ptr;
    using List = typename NodePointers<ShortintType>::List;
    using ListPtr = typename NodePointers<ShortintType>::ListPtr;
    using DataType::operator=;
    using DataType::operator==;
    using DataType::operator!=;

    /**
     * Constructor, m_node_type is set to NodeType::ShortintType.
     */
    ShortintType(const std::string &filename = "", uint32_t line = 0);

    /**
     * Constructor, m_node_type is set to NodeType::ShortintType.
     */
    ShortintType(const Dimension::ListPtr packed_dims, const DataType::SigningEnum &signing,
                 const std::string &filename = "", uint32_t line = 0);

    /**
     * Assignment operator, do not affect children.
     */
    virtual ShortintType &operator=(const ShortintType &rhs);

    /**
     * Assignment operator, do not affect children.
     */
    virtual Node &operator=(const Node &rhs) override;

    /**
     * Return true if the ShortintType nodes are the same, do not check children.
     */
    virtual bool operator==(const ShortintType &rhs) const;

    /**
     * Return true if the ShortintType nodes are the same, do not check children.
     */
    virtual bool operator==(const Node &rhs) const override;

    /**
     * Return true if the ShortintType nodes are the same, do not check children.
     */
    virtual bool operator!=(const ShortintType &rhs) const;

    /**
     * Return true if the ShortintType nodes are the same, do not check children.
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
};

std::ostream &operator<<(std::ostream &os, const ShortintType &p);
std::ostream &operator<<(std::ostream &os, const ShortintType::Ptr p);

} // namespace AST
} // namespace Veriparse

#endif