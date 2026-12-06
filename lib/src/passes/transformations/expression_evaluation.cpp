// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/expression_evaluation.hpp>
#include <veriparse/passes/transformations/function_evaluation.hpp>
#include <veriparse/passes/transformations/expression_operators.hpp>
#include <veriparse/passes/transformations/expression_operators_dispatcher.hpp>
#include <veriparse/passes/transformations/unbased_unsized.hpp>
#include <veriparse/passes/transformations/param_value.hpp>
#include <veriparse/logger/logger.hpp>
#include <veriparse/misc/math.hpp>
#include <veriparse/AST/nodes.hpp>

#include <algorithm>
#include <iterator>
#include <functional>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

ExpressionEvaluation::ExpressionEvaluation() {}

ExpressionEvaluation::ExpressionEvaluation(const ReplaceMap &replace_map)
    : m_replace_map(replace_map)
{
}

ExpressionEvaluation::ExpressionEvaluation(const FunctionMap &function_map)
    : m_function_map(function_map)
{
}

ExpressionEvaluation::ExpressionEvaluation(const ReplaceMap &replace_map,
                                           const FunctionMap &function_map)
    : m_replace_map(replace_map), m_function_map(function_map)
{
}

bool ExpressionEvaluation::evaluate_node(const AST::Node::Ptr &node, mpz_class &value)
{
    const auto &eval_node = evaluate_node(node);
    if(eval_node) {
        switch(eval_node->get_node_type()) {
        case AST::NodeType::IntConstN:
            value = AST::cast_to<AST::IntConstN>(eval_node)->get_value();
            return true;

        case AST::NodeType::FloatConst:
            // cpp_int has no direct construction from double; truncate via
            // our helper, which is safe over the full double range (the
            // naive static_cast<long long>(d) would be UB for |d| >= 2^63).
            value = Misc::double_to_bignum(AST::cast_to<AST::FloatConst>(eval_node)->get_value());
            return true;

        default:
            break;
        }
    }

    return false;
}

bool ExpressionEvaluation::evaluate_node(const AST::Node::Ptr &node, double &value)
{
    const auto &eval_node = evaluate_node(node);
    if(eval_node) {
        switch(eval_node->get_node_type()) {
        case AST::NodeType::IntConstN:
            value = AST::cast_to<AST::IntConstN>(eval_node)->get_value().convert_to<double>();
            return true;

        case AST::NodeType::FloatConst:
            value = AST::cast_to<AST::FloatConst>(eval_node)->get_value();
            return true;

        default:
            break;
        }
    }

    return false;
}

AST::Node::Ptr ExpressionEvaluation::evaluate_node(const AST::Node::Ptr node)
{
    if(node) {
        if(node->is_node_type(AST::NodeType::Cond)) {
            AST::Cond::Ptr cond_node = AST::cast_to<AST::Cond>(node);
            AST::Node::Ptr cond_value = evaluate_node(cond_node->get_cond());
            AST::Node::Ptr cond_true = evaluate_node(cond_node->get_left());
            AST::Node::Ptr cond_false = evaluate_node(cond_node->get_right());
            return evaluate_constant_node(AST::NodeType::Cond, cond_value, cond_true, cond_false);
        } else if(node->is_node_category(AST::NodeType::UnaryOperator)) {
            AST::UnaryOperator::Ptr unary_node = AST::cast_to<AST::UnaryOperator>(node);
            AST::Node::Ptr right = evaluate_node(unary_node->get_right());
            return evaluate_constant_node(unary_node->get_node_type(), right);
        } else if(node->is_node_category(AST::NodeType::Operator)) {
            AST::Operator::Ptr binary_node = AST::cast_to<AST::Operator>(node);
            if(UnbasedUnsized::is_comparison(binary_node->get_node_type())) {
                // The operands of a comparison are sized to the wider of the
                // two (IEEE 1800-2017 §11.6.1): an unbased unsized operand
                // takes the width of the other one.
                AST::Node::Ptr left, right;
                if(evaluate_comparison_operands(binary_node, left, right)) {
                    return evaluate_constant_node(binary_node->get_node_type(), left, right);
                }
                return nullptr;
            }
            AST::Node::Ptr left = evaluate_node(binary_node->get_left());
            AST::Node::Ptr right = evaluate_node(binary_node->get_right());
            return evaluate_constant_node(binary_node->get_node_type(), left, right);
        } else if(node->is_node_type(AST::NodeType::Pointer)) {
            AST::Pointer::Ptr pointer_node = AST::cast_to<AST::Pointer>(node);
            AST::IntConstN::Ptr var =
                AST::cast_to<AST::IntConstN>(evaluate_node(pointer_node->get_var()));
            AST::IntConstN::Ptr ptr =
                AST::cast_to<AST::IntConstN>(evaluate_node(pointer_node->get_ptr()));
            pointer<AST::IntConstN::Ptr> op;
            return AST::to_node(op(var, ptr));
        } else if(node->is_node_type(AST::NodeType::Partselect)) {
            AST::Partselect::Ptr partselect_node = AST::cast_to<AST::Partselect>(node);
            AST::IntConstN::Ptr var =
                AST::cast_to<AST::IntConstN>(evaluate_node(partselect_node->get_var()));
            AST::IntConstN::Ptr msb =
                AST::cast_to<AST::IntConstN>(evaluate_node(partselect_node->get_msb()));
            AST::IntConstN::Ptr lsb =
                AST::cast_to<AST::IntConstN>(evaluate_node(partselect_node->get_lsb()));
            partselect<AST::IntConstN::Ptr> op;
            return AST::to_node(op(var, msb, lsb));
        } else if(node->is_node_category(AST::NodeType::PartselectIndexed)) {
            AST::PartselectIndexed::Ptr partselect_node =
                AST::cast_to<AST::PartselectIndexed>(node);
            AST::Node::Ptr var = evaluate_node(partselect_node->get_var());
            AST::Node::Ptr index = evaluate_node(partselect_node->get_index());
            AST::Node::Ptr size = evaluate_node(partselect_node->get_size());
            return evaluate_constant_node(node->get_node_type(), var, index, size);
        } else if(node->is_node_type(AST::NodeType::SystemCall)) {
            AST::SystemCall::Ptr syscall_node = AST::cast_to<AST::SystemCall>(node);
            AST::Node::ListPtr syscall_args = syscall_node->get_args();
            if(syscall_args) {
                AST::Node::ListPtr args = std::make_shared<AST::Node::List>();
                for(AST::Node::Ptr &syscall_arg : *syscall_args) {
                    args->push_back(evaluate_node(syscall_arg));
                }
                return evaluate_system_call(syscall_node->get_syscall(), args,
                                            syscall_node->get_filename(), syscall_node->get_line());
            }
        } else if(node->is_node_type(AST::NodeType::SizeCast)) {
            // W'(expr) is what a W-bit vector holds once assigned the
            // expression; the cast keeps the sign of its operand (IEEE
            // 1800-2017 §6.24.1).
            const auto &cast = AST::cast_to<AST::SizeCast>(node);
            mpz_class width;
            const AST::Node::Ptr expr = evaluate_node(cast->get_expr());
            if(expr && expr->is_node_type(AST::NodeType::IntConstN) &&
               evaluate_node(cast->get_size(), width) && width > 0 && width <= INT32_MAX) {
                const auto &value = AST::cast_to<AST::IntConstN>(expr);
                // An unsized decimal number is signed (§5.7.1), whatever
                // the constant records.
                const bool is_signed =
                    value->get_sign() || (value->get_size() < 0 && value->get_base() == 10);
                return ParamValue::to_width(value->get_value(), width.convert_to<std::uint64_t>(),
                                            is_signed, node, value->get_base());
            }
        } else if(node->is_node_type(AST::NodeType::SigningCast)) {
            const auto &cast = AST::cast_to<AST::SigningCast>(node);
            const AST::Node::Ptr expr = evaluate_node(cast->get_expr());
            if(expr && expr->is_node_type(AST::NodeType::IntConstN)) {
                const auto &value = AST::cast_to<AST::IntConstN>(expr);
                const int size = value->get_size() < 0 ? 32 : value->get_size();
                return ParamValue::to_width(value->get_value(), size,
                                            cast->get_signing() ==
                                                AST::SigningCast::SigningEnum::SIGNED,
                                            node, value->get_base());
            }
        } else if(node->is_node_type(AST::NodeType::IntConstN)) {
            return node->clone();
        } else if(node->is_node_type(AST::NodeType::FloatConst)) {
            return node->clone();
        } else if(node->is_node_type(AST::NodeType::Identifier)) {
            // A hierarchical reference (u1.sig, p.field) is not this scope's
            // name: its leaf must not evaluate as a local value.
            const auto &identifier = AST::cast_to<AST::Identifier>(node);
            if(!identifier->get_hier()) {
                ReplaceMap::const_iterator search = m_replace_map.find(identifier->get_name());
                if(search != m_replace_map.cend()) {
                    return search->second->clone();
                }
            }
        } else if(node->is_node_type(AST::NodeType::FunctionCall)) {
            // Same for a hierarchical call (u1.f()): the leaf does not name a
            // local function.
            if(AST::cast_to<AST::FunctionCall>(node)->get_hier()) {
                return nullptr;
            }
            if(!m_function_map.empty()) {
                const auto &fcall = AST::cast_to<AST::FunctionCall>(node);
                const auto &fcall_copy = AST::cast_to<AST::FunctionCall>(node->clone());
                const auto &fargs = fcall->get_args();
                if(fargs) {
                    const auto &fargs_resolved = std::make_shared<AST::Node::List>();
                    for(const auto &farg : *fargs) {
                        const auto &resolved = evaluate_node(farg);
                        if(!resolved) {
                            return nullptr;
                        }
                        fargs_resolved->push_back(resolved);
                    }
                    fcall_copy->set_args(fargs_resolved);
                    return FunctionEvaluation().evaluate(fcall_copy, m_function_map);
                }
                return FunctionEvaluation().evaluate(fcall, m_function_map);
            }
            LOG_DEBUG_N(node) << "No function definition given to evaluate expression";
        }
    }
    return nullptr;
}

bool ExpressionEvaluation::evaluate_comparison_operands(const AST::Operator::Ptr &node,
                                                        AST::Node::Ptr &left, AST::Node::Ptr &right)
{
    const auto &raw_left = node->get_left();
    const auto &raw_right = node->get_right();
    const bool lit_left = raw_left && raw_left->is_node_type(AST::NodeType::UnbasedUnsizedConst);
    const bool lit_right = raw_right && raw_right->is_node_type(AST::NodeType::UnbasedUnsizedConst);

    left = lit_left ? nullptr : evaluate_node(raw_left);
    right = lit_right ? nullptr : evaluate_node(raw_right);

    // Self-determined, a lone unbased unsized literal is one bit (§5.7.1).
    std::uint64_t width = 1;
    if(lit_left != lit_right) {
        const auto &other = lit_left ? right : left;
        if(!other || !other->is_node_type(AST::NodeType::IntConstN)) {
            return false;
        }
        const int size = AST::cast_to<AST::IntConstN>(other)->get_size();
        width = size < 0 ? 32 : static_cast<std::uint64_t>(size);
    }
    if(lit_left) {
        left =
            UnbasedUnsized::sized(AST::cast_to<AST::UnbasedUnsizedConst>(raw_left), width, false);
    }
    if(lit_right) {
        right =
            UnbasedUnsized::sized(AST::cast_to<AST::UnbasedUnsizedConst>(raw_right), width, false);
    }
    return left && right;
}

AST::Node::Ptr ExpressionEvaluation::evaluate_system_call(const std::string &call,
                                                          const AST::Node::ListPtr args,
                                                          const std::string &filename,
                                                          uint32_t line)
{
    if(!args) {
        return nullptr;
    }

    if(call == "clog2") {
        if(args->size() != 1) {
            LOG_WARNING << filename << ":" << line << ": too much arguments in " << call;
            return nullptr;
        }
        return expression_operator_unary<clog2>(args->front());
    } else if(call == "unsigned") {
        if(args->size() != 1) {
            LOG_WARNING << filename << ":" << line << ": too much arguments in " << call;
            return nullptr;
        }
        return expression_operator_unary<unsigned_fct>(args->front());
    } else if(call == "signed") {
        if(args->size() != 1) {
            LOG_WARNING << filename << ":" << line << ": too much arguments in " << call;
            return nullptr;
        }
        return expression_operator_unary<signed_fct>(args->front());
    }

    return nullptr;
}

AST::Node::Ptr ExpressionEvaluation::evaluate_constant_node(const AST::NodeType operation,
                                                            const AST::Node::Ptr node0)
{
    switch(operation) {
    case AST::NodeType::Uplus:
        return expression_operator_unary<uplus>(node0);
    case AST::NodeType::Uminus:
        return expression_operator_unary<uminus>(node0);
    case AST::NodeType::Ulnot:
        return expression_operator_unary_nofloat<ulnot>(node0);
    case AST::NodeType::Unot:
        return expression_operator_unary_nofloat<unot>(node0);
    case AST::NodeType::Uand:
        return expression_operator_unary_nofloat<uand>(node0);
    case AST::NodeType::Unand:
        return expression_operator_unary_nofloat<unand>(node0);
    case AST::NodeType::Uor:
        return expression_operator_unary_nofloat<uor>(node0);
    case AST::NodeType::Unor:
        return expression_operator_unary_nofloat<unor>(node0);
    case AST::NodeType::Uxor:
        return expression_operator_unary_nofloat<uxor>(node0);
    case AST::NodeType::Uxnor:
        return expression_operator_unary_nofloat<uxnor>(node0);
    default:
        return nullptr;
    }
}

AST::Node::Ptr ExpressionEvaluation::evaluate_constant_node(const AST::NodeType operation,
                                                            const AST::Node::Ptr node0,
                                                            const AST::Node::Ptr node1)
{
    switch(operation) {
    case AST::NodeType::Power:
        return expression_operator_binary<power>(node0, node1);
    case AST::NodeType::Times:
        return expression_operator_binary<times>(node0, node1);
    case AST::NodeType::Divide:
        return expression_operator_binary<divide>(node0, node1);
    case AST::NodeType::Mod:
        return expression_operator_binary<mod>(node0, node1);
    case AST::NodeType::Plus:
        return expression_operator_binary<plus>(node0, node1);
    case AST::NodeType::Minus:
        return expression_operator_binary<minus>(node0, node1);
    case AST::NodeType::Sll:
        return expression_operator_binary_nofloat<sll>(node0, node1);
    case AST::NodeType::Srl:
        return expression_operator_binary_nofloat<srl>(node0, node1);
    case AST::NodeType::Sra:
        return expression_operator_binary_nofloat<sra>(node0, node1);
    case AST::NodeType::LessThan:
        return expression_operator_binary<less_than>(node0, node1);
    case AST::NodeType::GreaterThan:
        return expression_operator_binary<greater_than>(node0, node1);
    case AST::NodeType::LessEq:
        return expression_operator_binary<less_equal>(node0, node1);
    case AST::NodeType::GreaterEq:
        return expression_operator_binary<greater_equal>(node0, node1);
    case AST::NodeType::Eq:
        return expression_operator_binary<equal>(node0, node1);
    case AST::NodeType::NotEq:
        return expression_operator_binary<not_equal>(node0, node1);
    case AST::NodeType::Eql:
        return expression_operator_binary_nofloat<case_equal>(node0, node1);
    case AST::NodeType::NotEql:
        return expression_operator_binary_nofloat<case_not_equal>(node0, node1);
    case AST::NodeType::And:
        return expression_operator_binary_nofloat<bitwise_and>(node0, node1);
    case AST::NodeType::Xor:
        return expression_operator_binary_nofloat<bitwise_xor>(node0, node1);
    case AST::NodeType::Xnor:
        return expression_operator_binary_nofloat<bitwise_xnor>(node0, node1);
    case AST::NodeType::Or:
        return expression_operator_binary_nofloat<bitwise_or>(node0, node1);
    case AST::NodeType::Land:
        return expression_operator_binary<logical_and>(node0, node1);
    case AST::NodeType::Lor:
        return expression_operator_binary<logical_or>(node0, node1);
    default:
        return nullptr;
    }
}

AST::Node::Ptr ExpressionEvaluation::evaluate_constant_node(const AST::NodeType operation,
                                                            const AST::Node::Ptr node0,
                                                            const AST::Node::Ptr node1,
                                                            const AST::Node::Ptr node2)
{
    switch(operation) {
    case AST::NodeType::Cond:
        return expression_operator_ternary<ternary>(node0, node1, node2);
    case AST::NodeType::PartselectMinusIndexed: {
        partselect_minus<AST::IntConstN::Ptr> op;
        return op(AST::cast_to<AST::IntConstN>(node0), AST::cast_to<AST::IntConstN>(node1),
                  AST::cast_to<AST::IntConstN>(node2));
    }

    case AST::NodeType::PartselectPlusIndexed: {
        partselect_plus<AST::IntConstN::Ptr> op;
        return op(AST::cast_to<AST::IntConstN>(node0), AST::cast_to<AST::IntConstN>(node1),
                  AST::cast_to<AST::IntConstN>(node2));
    }
    default:
        return nullptr;
    }
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
