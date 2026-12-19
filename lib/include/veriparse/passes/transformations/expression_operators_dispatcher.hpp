// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_PASSES_TRANSFORMATIONS_EXPRESSION_OPERATORS_DISPATCHER
#define VERIPARSE_PASSES_TRANSFORMATIONS_EXPRESSION_OPERATORS_DISPATCHER

#include <veriparse/AST/nodes.hpp>
#include <memory>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

template <template <class> class UNARY_OP>
inline AST::Node::Ptr expression_operator_unary(AST::Node::Ptr x)
{
    if(x) {
        if(x->get_node_type() == AST::NodeType::IntConstN) {
            UNARY_OP<AST::IntConstN::Ptr> op;
            return op(AST::cast_to<AST::IntConstN>(x));
        } else {
            LOG_WARNING << x->get_filename() << ":" << x->get_line()
                        << ": could not evaluate unary expression";
        }
    }
    return nullptr;
}

template <template <class> class BINARY_OP>
inline AST::Node::Ptr expression_operator_binary(AST::Node::Ptr x, AST::Node::Ptr y)
{
    if(x && y) {
        if((x->is_node_type(AST::NodeType::IntConstN)) &&
           (y->is_node_type(AST::NodeType::IntConstN))) {
            BINARY_OP<AST::IntConstN::Ptr> op;
            return op(AST::cast_to<AST::IntConstN>(x), AST::cast_to<AST::IntConstN>(y));
        } else {
            LOG_WARNING << x->get_filename() << ":" << x->get_line()
                        << ": could not evaluate binary expression";
        }
    }
    return nullptr;
}

template <template <class, class> class TERNARY_OP>
AST::Node::Ptr expression_operator_ternary(const AST::Node::Ptr x, const AST::Node::Ptr y,
                                           const AST::Node::Ptr z)
{
    if(x && y && z) {
        switch(x->get_node_type()) {
        case AST::NodeType::IntConstN: {
            TERNARY_OP<AST::IntConstN::Ptr, AST::Node::Ptr> op;
            return op(AST::cast_to<AST::IntConstN>(x), y, z);
        }

        default:
            LOG_WARNING << x->get_filename() << ":" << x->get_line()
                        << ": could not evaluate ternary expression";
        }
    }
    return nullptr;
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse

#endif
