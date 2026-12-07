// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/constant_folding.hpp>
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

// A position is written as a plain number: `[32'd3:0]` is `[3:0]`.
AST::Node::Ptr as_position(const AST::Node::Ptr &value)
{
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
    m_widths.clear();
    m_ambiguous.clear();
    collect_widths(node);
    return process(node, nullptr);
}

void ConstantFolding::collect_widths(const AST::Node::Ptr &node)
{
    if(!node) {
        return;
    }
    if(node->is_node_category(AST::NodeType::Declaration)) {
        const auto &decl = AST::cast_to<AST::Declaration>(node);
        const std::string &name = decl->get_name();
        // Two declarations of one name are in two scopes: which one a
        // reference binds to is not known here.
        if(m_ambiguous.count(name) != 0 || m_widths.erase(name) != 0) {
            m_ambiguous.insert(name);
        } else if(node->is_node_category(AST::NodeType::Var) ||
                  node->is_node_category(AST::NodeType::Net)) {
            std::uint64_t width = 0;
            bool is_signed = false;
            const bool unpacked = decl->get_unpacked_dims() && !decl->get_unpacked_dims()->empty();
            if(!unpacked && decl->get_type() &&
               UnbasedUnsized::type_width(decl->get_type(), width, is_signed) && width != 0) {
                m_widths.emplace(name, width);
            } else {
                m_ambiguous.insert(name);
            }
        } else {
            m_ambiguous.insert(name);
        }
    }
    // A function names its return variable, of another width.
    if(node->is_node_type(AST::NodeType::Function)) {
        const std::string &name = AST::cast_to<AST::Function>(node)->get_name();
        m_widths.erase(name);
        m_ambiguous.insert(name);
    } else if(node->is_node_type(AST::NodeType::Task)) {
        const std::string &name = AST::cast_to<AST::Task>(node)->get_name();
        m_widths.erase(name);
        m_ambiguous.insert(name);
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        collect_widths(child);
    }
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
    const auto known = m_widths.find(identifier->get_name());
    if(known == m_widths.end()) {
        return false;
    }
    width = known->second;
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
        const auto known = m_widths.find(AST::cast_to<AST::Declaration>(node)->get_name());
        if(known != m_widths.end()) {
            fold_assigned(node->is_node_category(AST::NodeType::Var)
                              ? AST::cast_to<AST::Var>(node)->get_init()
                              : AST::cast_to<AST::Net>(node)->get_cont_assign(),
                          known->second);
        }
    }

    if(!node->is_node_category(AST::NodeType::Constant)) {
        // An expression that takes its width from its context is replaced
        // only by a constant that stands for it in every context.
        ExpressionEvaluation evaluation(m_function_map);
        const auto &expr = is_self_determined(parent, node) ? evaluation.evaluate_node(node)
                                                            : evaluation.evaluate_any_context(node);
        if(expr) {
            parent->replace(node, is_position(parent, node) ? as_position(expr) : expr);
        }
    } else if(is_position(parent, node)) {
        const auto &plain = as_position(node);
        if(plain != node) {
            parent->replace(node, plain);
        }
    }

    return recurse_in_childs(node);
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
