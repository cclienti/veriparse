// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/constant_folding.hpp>
#include <veriparse/passes/transformations/param_value.hpp>
#include <veriparse/passes/transformations/unbased_unsized.hpp>
#include <veriparse/passes/transformations/ast_replace.hpp>
#include <veriparse/passes/transformations/expression_evaluation.hpp>
#include <veriparse/logger/logger.hpp>
#include <cstdint>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

namespace
{

// True when @p node stands where an expression is self-determined (IEEE
// 1800-2017 §11.6.1, Table 11-21): its width is its own, whatever is
// around it. Anywhere else the context may give the expression a wider
// width or another sign.
bool is_self_determined(const AST::Node::Ptr &parent, const AST::Node::Ptr &node)
{
    if(!parent) {
        return false;
    }
    if(parent->is_node_category(AST::NodeType::Concat) ||
       parent->is_node_type(AST::NodeType::Repeat) ||
       parent->is_node_category(AST::NodeType::Dimension) ||
       parent->is_node_type(AST::NodeType::SigningCast) ||
       parent->is_node_type(AST::NodeType::SystemCall) ||
       parent->is_node_type(AST::NodeType::DelayStatement)) {
        return true;
    }
    // An index, and the bounds of a part-select.
    if(parent->is_node_category(AST::NodeType::Indirect)) {
        return AST::cast_to<AST::Indirect>(parent)->get_var() != node;
    }
    switch(parent->get_node_type()) {
    // The size of a cast. Its operand is assigned to a vector of that
    // size (§6.24.1): it may be evaluated wider than it is.
    case AST::NodeType::SizeCast:
        return AST::cast_to<AST::SizeCast>(parent)->get_size() == node;
    case AST::NodeType::IfStatement:
        return AST::cast_to<AST::IfStatement>(parent)->get_cond() == node;
    case AST::NodeType::WhileStatement:
        return AST::cast_to<AST::WhileStatement>(parent)->get_cond() == node;
    case AST::NodeType::DoWhileStatement:
        return AST::cast_to<AST::DoWhileStatement>(parent)->get_cond() == node;
    case AST::NodeType::ForStatement:
        return AST::cast_to<AST::ForStatement>(parent)->get_cond() == node;
    case AST::NodeType::RepeatStatement:
        return AST::cast_to<AST::RepeatStatement>(parent)->get_times() == node;
    case AST::NodeType::Cond:
        return AST::cast_to<AST::Cond>(parent)->get_cond() == node;
    // The operands of a logical operator and of a reduction.
    case AST::NodeType::Land:
    case AST::NodeType::Lor:
    case AST::NodeType::Ulnot:
    case AST::NodeType::Uand:
    case AST::NodeType::Unand:
    case AST::NodeType::Uor:
    case AST::NodeType::Unor:
    case AST::NodeType::Uxor:
    case AST::NodeType::Uxnor:
        return true;
    // The amount of a shift and the exponent of a power.
    case AST::NodeType::Sll:
    case AST::NodeType::Srl:
    case AST::NodeType::Sra:
    case AST::NodeType::Power:
        return AST::cast_to<AST::Operator>(parent)->get_right() == node;
    default:
        return false;
    }
}

// True when @p node names a position or a count: a bound of a range, an
// index, a number of replications, the size of a cast. Its value alone is
// read, neither its width nor its sign.
bool is_position(const AST::Node::Ptr &parent, const AST::Node::Ptr &node)
{
    if(parent->is_node_category(AST::NodeType::Dimension)) {
        return true;
    }
    if(parent->is_node_category(AST::NodeType::Indirect)) {
        return AST::cast_to<AST::Indirect>(parent)->get_var() != node;
    }
    if(parent->is_node_type(AST::NodeType::Repeat)) {
        return AST::cast_to<AST::Repeat>(parent)->get_times() == node;
    }
    if(parent->is_node_type(AST::NodeType::SizeCast)) {
        return AST::cast_to<AST::SizeCast>(parent)->get_size() == node;
    }
    return false;
}

// A real is no operand of a concatenation or a replication (IEEE 1800-2017
// §11.4.12): the run stops there.
void refuse_real_operand(const AST::Node::Ptr &parent, const AST::Node::Ptr &value)
{
    if(parent && parent->is_node_category(AST::NodeType::Concat) && value &&
       value->is_node_type(AST::NodeType::FloatConst)) {
        LOG_ERROR_N(value) << "a real is not an operand of a concatenation or a replication "
                           << "(IEEE 1800-2017 §11.4.12)";
        throw IllegalExpression("a real is an operand of a concatenation");
    }
}

// A position is written as a plain number: `[32'd3:0]` is `[3:0]`, and
// `[4.0:0]` is `[4:0]`.
AST::Node::Ptr as_position(const AST::Node::Ptr &given)
{
    AST::Node::Ptr value = given;
    if(given && given->is_node_type(AST::NodeType::FloatConst)) {
        mpz_class position;
        if(!ExpressionEvaluation::as_position(given, position)) {
            return given;
        }
        value = std::make_shared<AST::IntConstN>(10, -1, false, position, given->get_filename(),
                                                 given->get_line());
    }
    if(value && value->is_node_type(AST::NodeType::IntConstN)) {
        const auto &number = AST::cast_to<AST::IntConstN>(value);
        const bool negative = number->get_sign() && number->get_value() < 0;
        if(number->get_size() > 0 && !negative && number->get_value() >= 0 &&
           number->get_value() <= INT32_MAX) {
            return std::make_shared<AST::IntConstN>(10, -1, false, number->get_value(),
                                                    value->get_filename(), value->get_line());
        }
    }
    return value;
}

} // namespace

ConstantFolding::ConstantFolding(const FunctionMap &function_map) : m_function_map(function_map) {}

int ConstantFolding::run(AST::Node::Ptr node)
{
    m_types.clear();
    m_types.collect(node);
    return process(node, nullptr);
}

bool ConstantFolding::destination_width(const AST::Lvalue::Ptr &lvalue, std::uint64_t &width) const
{
    const AST::Node::Ptr var = lvalue ? lvalue->get_var() : nullptr;
    if(!var || !var->is_node_type(AST::NodeType::Identifier)) {
        return false;
    }
    const auto &identifier = AST::cast_to<AST::Identifier>(var);
    if(identifier->get_hier() || identifier->get_scope()) {
        return false;
    }
    const DeclaredTypes::Type *known = m_types.find(identifier->get_name());
    if(!known) {
        return false;
    }
    width = known->width;
    return true;
}

void ConstantFolding::fold_assigned(const AST::Rvalue::Ptr &rvalue, std::uint64_t width)
{
    const AST::Node::Ptr var = rvalue ? rvalue->get_var() : nullptr;
    if(!var || var->is_node_category(AST::NodeType::Constant)) {
        return;
    }
    // The constant that stands for the expression everywhere is the
    // narrowest; otherwise the expression takes the destination's width.
    ExpressionEvaluation evaluation(m_function_map);
    AST::Node::Ptr expr = evaluation.evaluate_any_context(var);
    if(!expr) {
        expr = evaluation.evaluate_node_at(var, width);
    }
    if(expr) {
        rvalue->replace(var, expr);
    }
}

int ConstantFolding::process(AST::Node::Ptr node, AST::Node::Ptr parent)
{
    if(!node) {
        return 0;
    }

    // An assignment gives its source the width of its destination when
    // that one is wider (IEEE 1800-2017 §11.6.1).
    std::uint64_t width = 0;
    if(node->is_node_category(AST::NodeType::Assign)) {
        const auto &assign = AST::cast_to<AST::Assign>(node);
        if(destination_width(assign->get_left(), width)) {
            fold_assigned(assign->get_right(), width);
        }
    } else if(node->is_node_category(AST::NodeType::Var) ||
              node->is_node_category(AST::NodeType::Net)) {
        const DeclaredTypes::Type *known =
            m_types.find(AST::cast_to<AST::Declaration>(node)->get_name());
        if(known) {
            fold_assigned(node->is_node_category(AST::NodeType::Var)
                              ? AST::cast_to<AST::Var>(node)->get_init()
                              : AST::cast_to<AST::Net>(node)->get_cont_assign(),
                          known->width);
        }
    }

    if(!node->is_node_category(AST::NodeType::Constant)) {
        // An expression that takes its width from its context is replaced
        // only by a constant that stands for it in every context.
        ExpressionEvaluation evaluation(m_function_map);
        const auto &expr = is_self_determined(parent, node) ? evaluation.evaluate_node(node)
                                                            : evaluation.evaluate_any_context(node);
        refuse_real_operand(parent, expr);
        if(expr) {
            parent->replace(node, is_position(parent, node) ? as_position(expr) : expr);
        }
    } else {
        refuse_real_operand(parent, node);
        if(is_position(parent, node)) {
            const auto &plain = as_position(node);
            if(plain != node) {
                parent->replace(node, plain);
            }
        }
    }

    return recurse_in_childs(node);
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
