// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/transformation_base.hpp>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

int TransformationBase::recurse(AST::Node::Ptr parent, AST::Node::ListPtr node_list,
                                ProcessFunction function)
{
    if(node_list) {
        for(const auto &node : *node_list) {
            // First error wins: the walk stops instead of transforming the
            // remaining siblings of a tree already known to be failing, so
            // the diagnostic names the root cause rather than trailing a
            // cascade of errors derived from it. (Returning the code as-is
            // also keeps a negative return code from cancelling a positive
            // one, which summing did.)
            const int ret = function(node, parent);
            if(ret) {
                return ret;
            }
        }
    }
    return 0;
}

int TransformationBase::recurse_in_childs(AST::Node::Ptr node)
{
    ProcessFunction process_function = [this](AST::Node::Ptr node, AST::Node::Ptr parent) -> int {
        return this->process(node, parent);
    };

    return recurse_in_childs(node, process_function);
}

int TransformationBase::recurse_in_childs(AST::Node::Ptr node, ProcessFunction function)
{
    int ret = 0;
    if(node) {
        ret = recurse(node, node->get_children(), function);
    }
    return ret;
}

bool TransformationBase::is_assertion_else(const AST::Node::Ptr &parent, const AST::Node::Ptr &node)
{
    return parent && node && parent->is_node_category(AST::NodeType::ImmediateAssertion) &&
           AST::cast_to<AST::ImmediateAssertion>(parent)->get_fail_statement() == node;
}

void TransformationBase::pickup_statements(AST::Node::Ptr parent, AST::Node::Ptr node,
                                           AST::Node::ListPtr stmts)
{
    if(stmts) {
        // Replace the unrolled statements in the parent block
        if(parent->is_node_type(AST::NodeType::Block)) {
            parent->replace(node, stmts);
        } else {
            // if the node to replace is already in a list,
            // we can directly replace the node by our
            // list. There is no need to create a block.
            bool node_in_list = parent->replace(node, stmts);

            // We create a block to store our list.
            if(!node_in_list) {
                AST::Block::Ptr block = std::make_shared<AST::Block>(stmts, "");
                parent->replace(node, block);
            }
        }
    } else if(is_assertion_else(parent, node)) {
        parent->replace(node, std::make_shared<AST::Block>(node->get_filename(), node->get_line()));
    } else {
        parent->replace(node, AST::Node::Ptr(nullptr));
    }
}

void TransformationBase::pickup_statements(AST::Node::Ptr parent, AST::Node::Ptr node,
                                           AST::Node::Ptr stmt)
{
    if(stmt) {
        AST::Node::ListPtr stmts;
        if(stmt->is_node_type(AST::NodeType::Block)) {
            stmts = AST::cast_to<AST::Block>(stmt)->get_statements();
        } else {
            stmts = std::make_shared<AST::Node::List>();
            stmts->push_back(stmt);
        }

        return pickup_statements(parent, node, stmts);
    } else {
        parent->replace(node, stmt);
    }
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
