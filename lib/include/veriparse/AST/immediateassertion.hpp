// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_AST_IMMEDIATEASSERTION_HPP
#define VERIPARSE_AST_IMMEDIATEASSERTION_HPP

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

class ImmediateAssertion : public Node
{
public:
    using Ptr = typename NodePointers<ImmediateAssertion>::Ptr;
    using List = typename NodePointers<ImmediateAssertion>::List;
    using ListPtr = typename NodePointers<ImmediateAssertion>::ListPtr;
    using Node::operator=;
    using Node::operator==;
    using Node::operator!=;

    enum class DeferralEnum
    {
        NONE,
        OBSERVED,
        FINAL
    };

    /**
     * Constructor, m_node_type is set to NodeType::ImmediateAssertion.
     */
    ImmediateAssertion(const std::string &filename = "", uint32_t line = 0);

    /**
     * Constructor, m_node_type is set to NodeType::ImmediateAssertion.
     */
    ImmediateAssertion(const Node::Ptr cond, const Node::Ptr pass_statement,
                       const Node::Ptr fail_statement, const DeferralEnum &deferral,
                       const std::string &filename = "", uint32_t line = 0);

    /**
     * Assignment operator, do not affect children.
     */
    virtual ImmediateAssertion &operator=(const ImmediateAssertion &rhs);

    /**
     * Assignment operator, do not affect children.
     */
    virtual Node &operator=(const Node &rhs) override;

    /**
     * Return true if the ImmediateAssertion nodes are the same, do not check children.
     */
    virtual bool operator==(const ImmediateAssertion &rhs) const;

    /**
     * Return true if the ImmediateAssertion nodes are the same, do not check children.
     */
    virtual bool operator==(const Node &rhs) const override;

    /**
     * Return true if the ImmediateAssertion nodes are the same, do not check children.
     */
    virtual bool operator!=(const ImmediateAssertion &rhs) const;

    /**
     * Return true if the ImmediateAssertion nodes are the same, do not check children.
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
     * Return the child cond.
     */
    virtual Node::Ptr get_cond(void) const { return m_cond; }

    /**
     * Return the child pass_statement.
     */
    virtual Node::Ptr get_pass_statement(void) const { return m_pass_statement; }

    /**
     * Return the child fail_statement.
     */
    virtual Node::Ptr get_fail_statement(void) const { return m_fail_statement; }

    /**
     * Change the child cond.
     */
    virtual void set_cond(Node::Ptr cond) { m_cond = cond; }

    /**
     * Change the child pass_statement.
     */
    virtual void set_pass_statement(Node::Ptr pass_statement) { m_pass_statement = pass_statement; }

    /**
     * Change the child fail_statement.
     */
    virtual void set_fail_statement(Node::Ptr fail_statement) { m_fail_statement = fail_statement; }

    /**
     * Return the property deferral.
     */
    virtual const DeferralEnum &get_deferral(void) const { return m_deferral; }

    /**
     * Change the property deferral.
     */
    virtual void set_deferral(const DeferralEnum &deferral) { m_deferral = deferral; }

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

    Node::Ptr m_cond{};
    Node::Ptr m_pass_statement{};
    Node::Ptr m_fail_statement{};
    DeferralEnum m_deferral{};
};

std::ostream &operator<<(std::ostream &os, const ImmediateAssertion &p);
std::ostream &operator<<(std::ostream &os, const ImmediateAssertion::Ptr p);

std::ostream &operator<<(std::ostream &os, const ImmediateAssertion::DeferralEnum p);

} // namespace AST
} // namespace Veriparse

#endif