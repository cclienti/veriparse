// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_PASSES_TRANSFORMATIONS_TRANSFORMATION_BASE
#define VERIPARSE_PASSES_TRANSFORMATIONS_TRANSFORMATION_BASE

#include <veriparse/AST/nodes.hpp>

#include <functional>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

class TransformationBase
{
protected:
    using ProcessFunction = std::function<int(AST::Node::Ptr, AST::Node::Ptr)>;

public:
    /**
     * @return zero on success
     */
    virtual int run(AST::Node::Ptr node) { return process(node, nullptr); }

protected:
    /**
     * @brief Method that process the current node.
     * @return zero on success.
     */
    virtual int process(AST::Node::Ptr node, AST::Node::Ptr parent) = 0;

    /**
     * @brief Call the process method for node in the list.
     * @return zero on success.
     */
    virtual int recurse(AST::Node::Ptr parent, AST::Node::ListPtr node_list,
                        ProcessFunction function);

    /**
     * @brief Call the process method for each child (and the
     * current node become the parent).
     * @return zero on success.
     */
    virtual int recurse_in_childs(AST::Node::Ptr node);

    /**
     * @brief Call the function method for each child (and the
     * current node become the parent).
     * @return zero on success.
     */
    virtual int recurse_in_childs(AST::Node::Ptr node, ProcessFunction function);

    /**
     * @brief Replace the given node in the parent by a list
     * of nodes list.
     *
     * If necessary a block can be added or the existing list
     * in the parent is appended with the stmts.
     *
     * This function is typically useful to replace a if node
     * by either the true or the false statements.
     *
     * @return nothing.
     */
    virtual void pickup_statements(AST::Node::Ptr parent, AST::Node::Ptr node,
                                   AST::Node::ListPtr stmts);

    /**
     * @brief Replace the given node in the parent by the stmt node.
     *
     * If necessary the given block can be merged with an existing block
     * in the parent to append the statements.
     *
     * This function is typically useful to replace a if node
     * by either the true or the false statements.
     *
     * @return nothing.
     */
    virtual void pickup_statements(AST::Node::Ptr parent, AST::Node::Ptr node, AST::Node::Ptr stmt);

    /**
     * @brief True when @p node is the `else` statement of the assertion
     * @p parent. It stays when it is empty: the null statement silences the
     * failure, where no `else` reports it (IEEE 1800-2017 16.3).
     */
    static bool is_assertion_else(const AST::Node::Ptr &parent, const AST::Node::Ptr &node);
};

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse

#endif
