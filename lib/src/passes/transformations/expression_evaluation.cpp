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
#include <cmath>
#include <iterator>
#include <functional>
#include <map>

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

bool ExpressionEvaluation::evaluate_truth(const AST::Node::Ptr &node, bool &value)
{
    const AST::Node::Ptr truth = ParamValue::as_condition(evaluate_node(node));
    if(!truth || !truth->is_node_type(AST::NodeType::IntConstN)) {
        return false;
    }
    value = AST::cast_to<AST::IntConstN>(truth)->get_value() != 0;
    return true;
}

bool ExpressionEvaluation::evaluate_count(const AST::Node::Ptr &node, mpz_class &value)
{
    return evaluate_integer(node, value);
}

bool ExpressionEvaluation::evaluate_integer(const AST::Node::Ptr &node, mpz_class &value)
{
    const AST::Node::Ptr result = evaluate_node(node);
    if(!result) {
        return false;
    }
    if(result->is_node_type(AST::NodeType::IntConstN)) {
        value = AST::cast_to<AST::IntConstN>(result)->get_value();
        return true;
    }
    if(!result->is_node_type(AST::NodeType::FloatConst)) {
        return false;
    }
    // The nearest integer, away from zero on a tie.
    const double real = AST::cast_to<AST::FloatConst>(result)->get_value();
    if(!std::isfinite(real)) {
        return false;
    }
    value = Misc::double_to_bignum(std::round(real));
    return true;
}

bool ExpressionEvaluation::evaluate_position(const AST::Node::Ptr &node, mpz_class &value)
{
    return as_position(evaluate_node(node), value);
}

bool ExpressionEvaluation::as_position(const AST::Node::Ptr &value, mpz_class &position)
{
    if(!value) {
        return false;
    }
    if(value->is_node_type(AST::NodeType::IntConstN)) {
        position = AST::cast_to<AST::IntConstN>(value)->get_value();
        return true;
    }
    if(!value->is_node_type(AST::NodeType::FloatConst)) {
        return false;
    }
    const double real = AST::cast_to<AST::FloatConst>(value)->get_value();
    if(!std::isfinite(real) || std::trunc(real) != real) {
        LOG_ERROR_N(value) << "the real " << real
                           << " is not a whole number: a range, an index, a count or a size is an "
                           << "integer (IEEE 1800-2017 §6.12.1)";
        throw IllegalExpression("a real that is not a whole number is used as a position");
    }
    position = Misc::double_to_bignum(real);
    return true;
}

bool ExpressionEvaluation::evaluate_real(const AST::Node::Ptr &node, double &value)
{
    const AST::Node::Ptr real = ParamValue::as_real(evaluate_node(node));
    if(!real || !real->is_node_type(AST::NodeType::FloatConst)) {
        return false;
    }
    value = AST::cast_to<AST::FloatConst>(real)->get_value();
    return true;
}

namespace
{

using Pow = unsigned;

mpz_class pow2(std::uint64_t bits) { return boost::multiprecision::pow(mpz_class(2), Pow(bits)); }

// A binary operator whose operands and result share one width and one sign
// (IEEE 1800-2017 Table 11-21: `i op j`, max(L(i), L(j))).
bool is_arithmetic(AST::NodeType type)
{
    switch(type) {
    case AST::NodeType::Plus:
    case AST::NodeType::Minus:
    case AST::NodeType::Times:
    case AST::NodeType::Divide:
    case AST::NodeType::Mod:
    case AST::NodeType::And:
    case AST::NodeType::Or:
    case AST::NodeType::Xor:
    case AST::NodeType::Xnor:
        return true;
    default:
        return false;
    }
}

// The result has the width of the left operand; the right one is
// self-determined.
bool is_shift_or_power(AST::NodeType type)
{
    switch(type) {
    case AST::NodeType::Sll:
    case AST::NodeType::Srl:
    case AST::NodeType::Sra:
    case AST::NodeType::Power:
        return true;
    default:
        return false;
    }
}

// An operator whose result is one unsigned bit: a comparison, a logical
// operator, a reduction.
bool is_one_bit(AST::NodeType type)
{
    switch(type) {
    case AST::NodeType::Ulnot:
    case AST::NodeType::Uand:
    case AST::NodeType::Unand:
    case AST::NodeType::Uor:
    case AST::NodeType::Unor:
    case AST::NodeType::Uxor:
    case AST::NodeType::Uxnor:
    case AST::NodeType::Land:
    case AST::NodeType::Lor:
        return true;
    default:
        return UnbasedUnsized::is_comparison(type);
    }
}

bool is_context_unary(AST::NodeType type)
{
    return type == AST::NodeType::Uplus || type == AST::NodeType::Uminus ||
           type == AST::NodeType::Unot;
}

// An operator that takes its width from its context, and gives it to its
// operands.
bool is_context_operator(const AST::Node::Ptr &node)
{
    const AST::NodeType type = node->get_node_type();
    return is_arithmetic(type) || is_shift_or_power(type) || is_context_unary(type) ||
           type == AST::NodeType::Cond;
}

// True when @p node is a function call or holds one.
bool has_call(const AST::Node::Ptr &node)
{
    if(!node) {
        return false;
    }
    if(node->is_node_type(AST::NodeType::FunctionCall)) {
        return true;
    }
    const auto &children = node->get_children();
    if(children) {
        for(const auto &child : *children) {
            if(has_call(child)) {
                return true;
            }
        }
    }
    return false;
}

// The widest expression evaluated at its width: beyond it the growing
// operators are used.
constexpr std::uint64_t max_width = 1U << 20;

// An operator that takes a real operand (IEEE 1800-2017 §11.3.1, Table
// 11-1); a comparison and a logical operator do too, and give one bit.
bool takes_reals(AST::NodeType type)
{
    switch(type) {
    case AST::NodeType::Plus:
    case AST::NodeType::Minus:
    case AST::NodeType::Times:
    case AST::NodeType::Divide:
    case AST::NodeType::Power:
    case AST::NodeType::Uplus:
    case AST::NodeType::Uminus:
    case AST::NodeType::Cond:
    case AST::NodeType::LessThan:
    case AST::NodeType::GreaterThan:
    case AST::NodeType::LessEq:
    case AST::NodeType::GreaterEq:
    case AST::NodeType::Eq:
    case AST::NodeType::NotEq:
    case AST::NodeType::Land:
    case AST::NodeType::Lor:
    case AST::NodeType::Ulnot:
        return true;
    default:
        return false;
    }
}

// The operator as it is written, for a message.
std::string written(AST::NodeType type)
{
    switch(type) {
    case AST::NodeType::Mod:
        return "operator '%'";
    case AST::NodeType::And:
        return "operator '&'";
    case AST::NodeType::Or:
        return "operator '|'";
    case AST::NodeType::Xor:
        return "operator '^'";
    case AST::NodeType::Xnor:
        return "operator '~^'";
    case AST::NodeType::Unot:
        return "operator '~'";
    case AST::NodeType::Sll:
        return "operator '<<'";
    case AST::NodeType::Srl:
        return "operator '>>'";
    case AST::NodeType::Sra:
        return "operator '>>>'";
    case AST::NodeType::Eql:
        return "operator '==='";
    case AST::NodeType::NotEql:
        return "operator '!=='";
    case AST::NodeType::Uand:
        return "reduction operator '&'";
    case AST::NodeType::Unand:
        return "reduction operator '~&'";
    case AST::NodeType::Uor:
        return "reduction operator '|'";
    case AST::NodeType::Unor:
        return "reduction operator '~|'";
    case AST::NodeType::Uxor:
        return "reduction operator '^'";
    case AST::NodeType::Uxnor:
        return "reduction operator '~^'";
    default:
        return std::string("operator '") + AST::NodeTypeToString(type) + "'";
    }
}

// Log that @p operation is given a real operand it does not take, at
// @p where, and throw.
[[noreturn]] void throw_refused(AST::NodeType operation, const AST::Node::Ptr &where)
{
    LOG_ERROR_N(where) << "the " << written(operation)
                       << " does not take a real operand (IEEE 1800-2017 §11.3.1, Table 11-1)";
    throw IllegalExpression("an operator that does not take a real is given one");
}

} // namespace

void ExpressionEvaluation::refuse_real(const AST::Node::Ptr &node)
{
    throw_refused(node->get_node_type(), node);
}

/**
 * A constant expression, evaluated as IEEE 1800-2017 §11.6 and §11.8 define
 * it: the type of the expression is found from its operands, then given to
 * them, and each operator works at that type.
 *
 * An integral type is a width and a sign. An unsized number is an operand
 * of the width of an integer, 32 bits (§5.7.1, Table 11-21): signed when it
 * is a plain decimal number or carries the `s` designator, unsigned
 * otherwise.
 *
 * An operator with a real operand is real when it takes reals (§11.3.1);
 * any other is an error. An integral operand of it is evaluated at its own
 * type, then converted (§11.8.2), so `4'd15 + 4'd1 + 1.5` is 1.5.
 */
class SizedExpression
{
public:
    struct Type
    {
        std::uint64_t width = 0;
        bool is_signed = false;
        /// The type real: no width, no sign.
        bool is_real = false;
    };

    struct Value
    {
        /// The value at the type asked, as the integer a vector of that
        /// type holds.
        mpz_class at;
        /// When @ref congruent: the integer the expression computes.
        mpz_class integer;
        /// True when, in every context at least as wide as the
        /// expression, signed or not, the value is @ref integer modulo
        /// two to the power of the width. A constant that holds that
        /// integer then stands for the expression.
        bool congruent = false;
    };

    explicit SizedExpression(ExpressionEvaluation &evaluator) : m_evaluator(evaluator) {}

    /// True when an operand of the expression typed last is unsized.
    bool has_unsized() const { return m_unsized; }

    /**
     * The self-determined type of @p node (§11.6.1, §11.8.1).
     *
     * @return false when an operand is not an integer or not a constant
     */
    bool type_of(const AST::Node::Ptr &node, Type &type)
    {
        if(!node) {
            return false;
        }
        const AST::NodeType kind = node->get_node_type();
        if(is_arithmetic(kind)) {
            const auto &op = AST::cast_to<AST::Operator>(node);
            Type left, right;
            if(!type_of(op->get_left(), left) || !type_of(op->get_right(), right)) {
                return false;
            }
            return combine(node, left, right, type);
        }
        if(is_shift_or_power(kind)) {
            const auto &op = AST::cast_to<AST::Operator>(node);
            const AST::Node::Ptr amount = operand(op->get_right());
            return type_of(op->get_left(), type) && amount && shifted(node, amount, type);
        }
        if(is_context_unary(kind)) {
            if(!type_of(AST::cast_to<AST::UnaryOperator>(node)->get_right(), type)) {
                return false;
            }
            if(type.is_real && !takes_reals(kind)) {
                ExpressionEvaluation::refuse_real(node);
            }
            return true;
        }
        if(kind == AST::NodeType::Cond) {
            const auto &cond = AST::cast_to<AST::Cond>(node);
            bool first = false;
            if(!truth(cond->get_cond(), first)) {
                return false;
            }
            // Only the operand selected is evaluated (IEEE 1800-2017
            // §11.4.11): the other one gives its type to the result, and
            // may hold a call that does not end at these values, as in
            // `v <= 1 ? 0 : 1 + f(v >> 1)`.
            Type left, right;
            if(!(first ? type_of(cond->get_left(), left)
                       : type_of_unselected(cond->get_left(), left)) ||
               !(first ? type_of_unselected(cond->get_right(), right)
                       : type_of(cond->get_right(), right))) {
                return false;
            }
            return combine(node, left, right, type);
        }
        if(kind == AST::NodeType::UnbasedUnsizedConst) {
            // One unsigned bit when self-determined (§5.7.1); 'x and 'z
            // have no value here.
            type = Type{1, false};
            return is_known_literal(node);
        }
        const AST::Node::Ptr leaf = operand(node);
        if(!leaf) {
            return false;
        }
        if(leaf->is_node_type(AST::NodeType::FloatConst)) {
            type = Type{0, false, true};
            return true;
        }
        const auto &number = AST::cast_to<AST::IntConstN>(leaf);
        if(!type_of_number(number, type)) {
            return false;
        }
        if(number->get_size() < 0) {
            m_unsized = true;
        }
        return true;
    }

    /**
     * The self-determined type of an operand a conditional operator does
     * not select. A call in it is not evaluated: it has the return type of
     * its function.
     *
     * @return false when that type is not known without evaluating a call
     */
    bool type_of_unselected(const AST::Node::Ptr &node, Type &type)
    {
        if(!has_call(node)) {
            return type_of(node, type);
        }
        const AST::NodeType kind = node->get_node_type();
        if(is_arithmetic(kind)) {
            const auto &op = AST::cast_to<AST::Operator>(node);
            Type left, right;
            if(!type_of_unselected(op->get_left(), left) ||
               !type_of_unselected(op->get_right(), right)) {
                return false;
            }
            return combine(node, left, right, type);
        }
        if(is_shift_or_power(kind)) {
            const auto &op = AST::cast_to<AST::Operator>(node);
            if(!type_of_unselected(op->get_left(), type)) {
                return false;
            }
            // An amount with a call is not evaluated: its type is not known.
            if(has_call(op->get_right())) {
                return true;
            }
            const AST::Node::Ptr amount = operand(op->get_right());
            return amount && shifted(node, amount, type);
        }
        if(is_context_unary(kind)) {
            if(!type_of_unselected(AST::cast_to<AST::UnaryOperator>(node)->get_right(), type)) {
                return false;
            }
            if(type.is_real && !takes_reals(kind)) {
                ExpressionEvaluation::refuse_real(node);
            }
            return true;
        }
        if(kind == AST::NodeType::Cond) {
            const auto &cond = AST::cast_to<AST::Cond>(node);
            Type left, right;
            if(!(has_call(cond->get_cond()) || operand(cond->get_cond()) != nullptr) ||
               !type_of_unselected(cond->get_left(), left) ||
               !type_of_unselected(cond->get_right(), right)) {
                return false;
            }
            return combine(node, left, right, type);
        }
        if(is_one_bit(kind)) {
            // One unsigned bit, whatever its operands are (Table 11-21).
            type = Type{1, false};
            return true;
        }
        if(kind == AST::NodeType::FunctionCall) {
            const auto &call = AST::cast_to<AST::FunctionCall>(node);
            if(m_evaluator.returns_real(call)) {
                type = Type{0, false, true};
                return true;
            }
            if(!m_evaluator.return_type(call, type.width, type.is_signed)) {
                return false;
            }
            // An integer returned is a plain number.
            if(type.width == 32 && type.is_signed) {
                m_unsized = true;
            }
            return true;
        }
        // The type is not known without the calls: the operand is
        // evaluated.
        return type_of(node, type);
    }

    /**
     * The value of @p node at @p type.
     *
     * @param own the self-determined type of the whole expression: the
     * narrowest context it is evaluated in
     * @return false when the expression has no constant value (a division
     * by zero, a negative power of zero)
     */
    bool value_of(const AST::Node::Ptr &node, const Type &type, const Type &own, Value &value)
    {
        m_own = own;
        return value_of(node, type, value);
    }

    /**
     * Evaluate a comparison: its operands are sized to the wider of the
     * two, and compared as signed when both are (§11.8.1).
     */
    bool compare(const AST::Operator::Ptr &node, bool &result)
    {
        Type left_type, right_type;
        if(!type_of(node->get_left(), left_type) || !type_of(node->get_right(), right_type)) {
            return false;
        }
        if(left_type.is_real || right_type.is_real) {
            // The operands are of the type real; an integral one is
            // evaluated at its own type, then converted (§11.8.2).
            if(!takes_reals(node->get_node_type())) {
                ExpressionEvaluation::refuse_real(node);
            }
            double left = 0.0, right = 0.0;
            if(!real_of(node->get_left(), left) || !real_of(node->get_right(), right)) {
                return false;
            }
            return compared(node->get_node_type(), left, right, result);
        }
        Type type;
        type.width = std::max(left_type.width, right_type.width);
        type.is_signed = left_type.is_signed && right_type.is_signed;
        Value left, right;
        if(!value_of(node->get_left(), type, type, left) ||
           !value_of(node->get_right(), type, type, right)) {
            return false;
        }
        return compared(node->get_node_type(), left.at, right.at, result);
    }

    /**
     * The value of a real @p node, or of an integral one at its own type,
     * converted (§11.8.2).
     *
     * @return false when the expression has no constant value, or one that
     * is infinite or not a number
     */
    bool real_of(const AST::Node::Ptr &node, double &result)
    {
        Type type;
        if(!type_of(node, type)) {
            return false;
        }
        if(!type.is_real) {
            Value value;
            const Type own = m_own;
            const bool known = value_of(node, type, type, value);
            m_own = own;
            if(!known) {
                return false;
            }
            result = value.at.convert_to<double>();
            return std::isfinite(result);
        }
        const AST::NodeType kind = node->get_node_type();
        if(is_arithmetic(kind) || kind == AST::NodeType::Power) {
            const auto &op = AST::cast_to<AST::Operator>(node);
            double left = 0.0, right = 0.0;
            if(!real_of(op->get_left(), left) || !real_of(op->get_right(), right)) {
                return false;
            }
            switch(kind) {
            case AST::NodeType::Plus:
                result = left + right;
                break;
            case AST::NodeType::Minus:
                result = left - right;
                break;
            case AST::NodeType::Times:
                result = left * right;
                break;
            case AST::NodeType::Divide:
                result = left / right;
                break;
            default:
                result = std::pow(left, right);
                break;
            }
            return std::isfinite(result);
        }
        if(is_context_unary(kind)) {
            if(!real_of(AST::cast_to<AST::UnaryOperator>(node)->get_right(), result)) {
                return false;
            }
            if(kind == AST::NodeType::Uminus) {
                result = -result;
            }
            return true;
        }
        if(kind == AST::NodeType::Cond) {
            const auto &cond = AST::cast_to<AST::Cond>(node);
            bool first = false;
            return truth(cond->get_cond(), first) &&
                   real_of(first ? cond->get_left() : cond->get_right(), result);
        }
        const AST::Node::Ptr leaf = operand(node);
        if(!leaf || !leaf->is_node_type(AST::NodeType::FloatConst)) {
            return false;
        }
        result = AST::cast_to<AST::FloatConst>(leaf)->get_value();
        return std::isfinite(result);
    }

    /// True when @p value is one non-negative integer in every context the
    /// expression may be given.
    bool is_exact(const Value &value) const
    {
        return value.congruent && value.integer >= 0 &&
               value.integer < pow2(m_own.is_signed ? m_own.width - 1 : m_own.width);
    }

    /// The base of the first operand, for the constant the expression
    /// becomes.
    int base_of(const AST::Node::Ptr &node)
    {
        const AST::NodeType kind = node->get_node_type();
        if(is_arithmetic(kind) || is_shift_or_power(kind)) {
            return base_of(AST::cast_to<AST::Operator>(node)->get_left());
        }
        if(is_context_unary(kind)) {
            return base_of(AST::cast_to<AST::UnaryOperator>(node)->get_right());
        }
        if(kind == AST::NodeType::Cond) {
            return base_of(AST::cast_to<AST::Cond>(node)->get_left());
        }
        if(kind == AST::NodeType::UnbasedUnsizedConst) {
            return 16;
        }
        const AST::IntConstN::Ptr leaf = number(node);
        return leaf ? leaf->get_base() : 10;
    }

    /// True for an unsized number that is signed: a plain decimal one, or
    /// one with the `s` designator (§5.7.1).
    static bool is_signed_unsized(const AST::IntConstN::Ptr &number)
    {
        return number->get_sign() || number->get_base() == 10;
    }

    /// The number of bits of @p value, without a sign.
    static std::uint64_t bits_of(const mpz_class &value)
    {
        const mpz_class magnitude = value < 0 ? mpz_class(-value) : value;
        return magnitude == 0
                   ? 1
                   : static_cast<std::uint64_t>(boost::multiprecision::msb(magnitude)) + 1;
    }

    /// Compare two values of one type: false when @p kind is not a
    /// comparison.
    template <class T>
    static bool compared(AST::NodeType kind, const T &left, const T &right, bool &result)
    {
        switch(kind) {
        case AST::NodeType::LessThan:
            result = left < right;
            return true;
        case AST::NodeType::GreaterThan:
            result = left > right;
            return true;
        case AST::NodeType::LessEq:
            result = left <= right;
            return true;
        case AST::NodeType::GreaterEq:
            result = left >= right;
            return true;
        case AST::NodeType::Eq:
        case AST::NodeType::Eql:
            result = left == right;
            return true;
        case AST::NodeType::NotEq:
        case AST::NodeType::NotEql:
            result = left != right;
            return true;
        default:
            return false;
        }
    }

private:
    // The type of an operator whose operands share its type (Table 11-21).
    // With a real operand, it is real when it takes reals (§11.3.1).
    static bool combine(const AST::Node::Ptr &node, const Type &left, const Type &right, Type &type)
    {
        if(left.is_real || right.is_real) {
            if(!takes_reals(node->get_node_type())) {
                ExpressionEvaluation::refuse_real(node);
            }
            type = Type{0, false, true};
            return true;
        }
        type.width = std::max(left.width, right.width);
        type.is_signed = left.is_signed && right.is_signed;
        type.is_real = false;
        return true;
    }

    // The type of a shift or a power, the type of its left operand given:
    // a power with a real operand is real, a shift takes none.
    static bool shifted(const AST::Node::Ptr &node, const AST::Node::Ptr &amount, Type &type)
    {
        if(type.is_real || amount->is_node_type(AST::NodeType::FloatConst)) {
            if(!takes_reals(node->get_node_type())) {
                ExpressionEvaluation::refuse_real(node);
            }
            type = Type{0, false, true};
        }
        return true;
    }

    // The value of a self-determined operand used as a condition: a real is
    // true when it is not 0.0.
    bool truth(const AST::Node::Ptr &node, bool &result)
    {
        const AST::Node::Ptr value = operand(node);
        if(!value) {
            return false;
        }
        if(value->is_node_type(AST::NodeType::FloatConst)) {
            result = AST::cast_to<AST::FloatConst>(value)->get_value() != 0.0;
        } else {
            result = AST::cast_to<AST::IntConstN>(value)->get_value() != 0;
        }
        return true;
    }

    // The type of a number: its size, or the width of an integer when it
    // has none. A number too large for an integer is as wide as it needs.
    static bool type_of_number(const AST::IntConstN::Ptr &number, Type &type)
    {
        if(number->get_size() == 0) {
            return false;
        }
        if(number->get_size() > 0) {
            type.width = static_cast<std::uint64_t>(number->get_size());
            type.is_signed = number->get_sign();
        } else {
            type.is_signed = is_signed_unsized(number);
            type.width = std::max<std::uint64_t>(32, bits_of(number->get_value()) +
                                                         (type.is_signed ? 1 : 0));
        }
        return type.width <= max_width;
    }

    bool value_of(const AST::Node::Ptr &node, const Type &type, Value &value)
    {
        const AST::NodeType kind = node->get_node_type();
        if(is_arithmetic(kind)) {
            const auto &op = AST::cast_to<AST::Operator>(node);
            Value left, right;
            if(!value_of(op->get_left(), type, left) || !value_of(op->get_right(), type, right)) {
                return false;
            }
            return arithmetic(kind, type, left, right, value);
        }
        if(is_shift_or_power(kind)) {
            const auto &op = AST::cast_to<AST::Operator>(node);
            Value left;
            if(!value_of(op->get_left(), type, left)) {
                return false;
            }
            return kind == AST::NodeType::Power
                       ? power(type, left, number(op->get_right()), value)
                       : shift(kind, type, left, number(op->get_right()), value);
        }
        if(is_context_unary(kind)) {
            Value right;
            if(!value_of(AST::cast_to<AST::UnaryOperator>(node)->get_right(), type, right)) {
                return false;
            }
            switch(kind) {
            case AST::NodeType::Uminus:
                value.at = normalize(-right.at, type);
                value.congruent = right.congruent;
                value.integer = -right.integer;
                return true;
            case AST::NodeType::Unot:
                // Every bit of the context is inverted.
                value.at = normalize(pow2(type.width) - 1 - pattern(right.at, type.width), type);
                value.congruent = false;
                return true;
            default:
                value = right;
                return true;
            }
        }
        if(kind == AST::NodeType::Cond) {
            const auto &cond = AST::cast_to<AST::Cond>(node);
            bool first = false;
            return truth(cond->get_cond(), first) &&
                   value_of(first ? cond->get_left() : cond->get_right(), type, value);
        }
        if(kind == AST::NodeType::UnbasedUnsizedConst) {
            // Every bit of the context is set to the value of the literal
            // (§5.7.1): '0 is 0 at any width, '1 depends on the width.
            if(!is_known_literal(node)) {
                return false;
            }
            const bool ones = AST::cast_to<AST::UnbasedUnsizedConst>(node)->get_value() ==
                              AST::UnbasedUnsizedConst::ValueEnum::ONE;
            value.at = ones ? normalize(pow2(type.width) - 1, type) : mpz_class(0);
            value.integer = value.at;
            value.congruent = !ones;
            return true;
        }

        const AST::IntConstN::Ptr leaf = number(node);
        if(!leaf) {
            return false;
        }
        if(leaf->get_size() < 0 && leaf->get_value() < 0) {
            // A negative unsized number is the negation of a number, as it
            // is written: every context negates at its own width.
            value.at = normalize(leaf->get_value(), type);
            value.integer = leaf->get_value();
            value.congruent = true;
            return true;
        }

        // A simple operand is extended to the width of the expression, with
        // its sign only when the expression is signed (§11.8.2).
        Type own;
        type_of_number(leaf, own);
        const mpz_class bits = pattern(leaf->get_value(), own.width);
        const bool negative = own.is_signed && bits >= pow2(own.width - 1);
        value.at = (type.is_signed && negative) ? bits - pow2(own.width) : bits;
        // Sign-extended in a signed context, zero-extended in an unsigned
        // one: a negative operand has no single value.
        value.congruent = !negative;
        value.integer = bits;
        return true;
    }

    // True for '0 and '1: the unbased unsized literals with a value.
    static bool is_known_literal(const AST::Node::Ptr &node)
    {
        if(!node || !node->is_node_type(AST::NodeType::UnbasedUnsizedConst)) {
            return false;
        }
        const auto value = AST::cast_to<AST::UnbasedUnsizedConst>(node)->get_value();
        return value == AST::UnbasedUnsizedConst::ValueEnum::ZERO ||
               value == AST::UnbasedUnsizedConst::ValueEnum::ONE;
    }

    // The constant an operand that keeps its own type evaluates to: a
    // number or a real. It is evaluated once: an operand may be a function
    // call.
    AST::Node::Ptr operand(const AST::Node::Ptr &node)
    {
        const auto known = m_operands.find(node.get());
        if(known != m_operands.end()) {
            return known->second;
        }
        AST::Node::Ptr folded;
        if(is_known_literal(node)) {
            // Self-determined, '0 and '1 are one unsigned bit (§5.7.1).
            folded = UnbasedUnsized::sized(AST::cast_to<AST::UnbasedUnsizedConst>(node), 1, false);
        } else if(node) {
            folded = m_evaluator.evaluate_node(node);
        }
        AST::Node::Ptr result;
        if(folded && (folded->is_node_type(AST::NodeType::IntConstN) ||
                      folded->is_node_type(AST::NodeType::FloatConst))) {
            result = folded;
        }
        m_operands.emplace(node.get(), result);
        return result;
    }

    // The number an integral operand evaluates to.
    AST::IntConstN::Ptr number(const AST::Node::Ptr &node)
    {
        const AST::Node::Ptr value = operand(node);
        return value && value->is_node_type(AST::NodeType::IntConstN)
                   ? AST::cast_to<AST::IntConstN>(value)
                   : nullptr;
    }

    // The bits of @p value in a vector of @p width bits, as a number.
    static mpz_class pattern(const mpz_class &value, std::uint64_t width)
    {
        const mpz_class modulus = pow2(width);
        mpz_class bits = value % modulus;
        if(bits < 0) {
            bits = bits + modulus;
        }
        return bits;
    }

    // The integer a vector of @p type holding the bits of @p value stands
    // for.
    static mpz_class normalize(const mpz_class &value, const Type &type)
    {
        const mpz_class bits = pattern(value, type.width);
        return (type.is_signed && bits >= pow2(type.width - 1)) ? bits - pow2(type.width) : bits;
    }

    // An integer too large to carry along is given up: the value is then
    // known at the type asked only.
    static bool is_small(const mpz_class &integer) { return bits_of(integer) <= max_integer_bits; }

    // An operator of a ring (+, -, *): the integers follow, whatever the
    // operands are.
    void ring(const Value &left, const Value &right, const mpz_class &integer, Value &value) const
    {
        value.congruent = left.congruent && right.congruent && is_small(integer);
        value.integer = integer;
    }

    // Any other operator: its result is the same in every context only
    // when its operands are.
    void pointwise(const Value &left, const Value &right, Value &value) const
    {
        value.congruent = is_exact(left) && is_exact(right);
        value.integer = value.at;
    }

    bool arithmetic(AST::NodeType kind, const Type &type, const Value &left, const Value &right,
                    Value &value) const
    {
        const std::uint64_t width = type.width;
        switch(kind) {
        case AST::NodeType::Plus:
            value.at = normalize(left.at + right.at, type);
            ring(left, right, left.integer + right.integer, value);
            return true;
        case AST::NodeType::Minus:
            value.at = normalize(left.at - right.at, type);
            ring(left, right, left.integer - right.integer, value);
            return true;
        case AST::NodeType::Times:
            value.at = normalize(left.at * right.at, type);
            if(left.congruent && right.congruent && is_small(left.integer) &&
               is_small(right.integer)) {
                ring(left, right, left.integer * right.integer, value);
            }
            return true;
        case AST::NodeType::Divide:
            // A division by zero is x.
            if(right.at == 0) {
                return false;
            }
            value.at = normalize(left.at / right.at, type);
            pointwise(left, right, value);
            return true;
        case AST::NodeType::Mod:
            if(right.at == 0) {
                return false;
            }
            value.at = normalize(left.at % right.at, type);
            pointwise(left, right, value);
            return true;
        case AST::NodeType::And:
            value.at = normalize(pattern(left.at, width) & pattern(right.at, width), type);
            pointwise(left, right, value);
            return true;
        case AST::NodeType::Or:
            value.at = normalize(pattern(left.at, width) | pattern(right.at, width), type);
            pointwise(left, right, value);
            return true;
        case AST::NodeType::Xor:
            value.at = normalize(pattern(left.at, width) ^ pattern(right.at, width), type);
            pointwise(left, right, value);
            return true;
        case AST::NodeType::Xnor:
            value.at = normalize(
                pow2(width) - 1 - (pattern(left.at, width) ^ pattern(right.at, width)), type);
            value.congruent = false;
            return true;
        default:
            return false;
        }
    }

    // The value of a self-determined operand, with its own sign.
    static mpz_class signed_value(const AST::IntConstN::Ptr &number)
    {
        if(number->get_size() < 0) {
            return number->get_value();
        }
        const std::uint64_t width = static_cast<std::uint64_t>(number->get_size());
        const mpz_class bits = pattern(number->get_value(), width);
        return (number->get_sign() && bits >= pow2(width - 1)) ? bits - pow2(width) : bits;
    }

    bool shift(AST::NodeType kind, const Type &type, const Value &left,
               const AST::IntConstN::Ptr &right, Value &value) const
    {
        // The amount is unsigned, whatever its operand (§11.4.10).
        Type amount_type;
        if(!type_of_number(right, amount_type)) {
            return false;
        }
        const mpz_class amount = pattern(right->get_value(), amount_type.width);
        const bool all = amount >= type.width;
        const Pow count = all ? Pow(type.width) : amount.convert_to<Pow>();
        switch(kind) {
        case AST::NodeType::Sll:
            value.at = all ? mpz_class(0) : normalize(left.at * pow2(count), type);
            value.congruent =
                left.congruent && amount <= max_integer_bits && is_small(left.integer);
            if(value.congruent) {
                value.integer = left.integer * pow2(amount.convert_to<Pow>());
                value.congruent = is_small(value.integer);
            }
            return true;
        case AST::NodeType::Srl:
            value.at = normalize(pattern(left.at, type.width) / pow2(count), type);
            break;
        case AST::NodeType::Sra:
            if(type.is_signed && left.at < 0) {
                // Filled with the sign: the division rounds down.
                value.at = -((-left.at + pow2(count) - 1) / pow2(count));
            } else {
                value.at = normalize(pattern(left.at, type.width) / pow2(count), type);
            }
            break;
        default:
            return false;
        }
        value.congruent = is_exact(left);
        value.integer = value.at;
        return true;
    }

    // IEEE 1800-2017 Table 11-4.
    bool power(const Type &type, const Value &left, const AST::IntConstN::Ptr &right,
               Value &value) const
    {
        const mpz_class exponent = signed_value(right);
        value.congruent = false;
        if(exponent == 0) {
            value.at = normalize(1, type);
            value.congruent = true;
            value.integer = 1;
            return true;
        }
        if(exponent < 0) {
            if(left.at == 0) {
                // x: no constant value.
                return false;
            }
            if(left.at == 1) {
                value.at = normalize(1, type);
            } else if(left.at == -1) {
                value.at = normalize(exponent % 2 != 0 ? -1 : 1, type);
            } else {
                value.at = 0;
            }
            return true;
        }
        // A huge power is not worth its bits: it is left as written.
        const bool trivial = left.at >= -1 && left.at <= 1;
        if(!trivial && exponent * type.width > (max_width << 4)) {
            return false;
        }
        if(trivial) {
            value.at = normalize(left.at == -1 && exponent % 2 == 0 ? mpz_class(1) : left.at, type);
        } else {
            value.at =
                normalize(boost::multiprecision::pow(left.at, exponent.convert_to<Pow>()), type);
        }
        if(left.congruent && is_small(left.integer) &&
           exponent * bits_of(left.integer) <= max_integer_bits) {
            value.integer = boost::multiprecision::pow(left.integer, exponent.convert_to<Pow>());
            value.congruent = true;
        }
        return true;
    }

    // The widest integer carried along an expression.
    static constexpr std::uint64_t max_integer_bits = 1U << 16;

    ExpressionEvaluation &m_evaluator;
    std::map<const AST::Node *, AST::Node::Ptr> m_operands;
    Type m_own;
    bool m_unsized = false;
};

namespace
{

// The constant an expression of @p type becomes. An expression of the type
// of an integer that holds an unsized number is written as a plain number,
// which has that type.
AST::Node::Ptr constant(const SizedExpression::Type &type, const mpz_class &value, bool unsized,
                        const AST::Node::Ptr &where, int base)
{
    if(unsized && type.width == 32 && type.is_signed) {
        return std::make_shared<AST::IntConstN>(10, -1, false, value, where->get_filename(),
                                                where->get_line());
    }
    return ParamValue::to_width(value, type.width, type.is_signed, where, base);
}

// The value of a variable is an operand of its own, where the number
// assigned was only written: the variable is taken as an integer, which is
// signed whatever the base of the number, and which an unsigned context
// extends with zeros when it is negative.
AST::Node::Ptr as_operand(const AST::Node::Ptr &value)
{
    if(value && value->is_node_type(AST::NodeType::IntConstN)) {
        const auto &number = AST::cast_to<AST::IntConstN>(value);
        if(number->get_size() < 0) {
            return ParamValue::as_integer(number, value);
        }
    }
    return value;
}

} // namespace

AST::Node::Ptr ExpressionEvaluation::evaluate_node(const AST::Node::Ptr node)
{
    return evaluate(node, Context::self);
}

AST::Node::Ptr ExpressionEvaluation::evaluate_assigned(const AST::Node::Ptr &node)
{
    return as_operand(evaluate(node, Context::assigned));
}

AST::Node::Ptr ExpressionEvaluation::evaluate_as_real(const AST::Node::Ptr &node)
{
    const AST::Node::Ptr real = ParamValue::as_real(evaluate_node(node));
    return real && real->is_node_type(AST::NodeType::FloatConst) ? real : nullptr;
}

AST::Node::Ptr ExpressionEvaluation::evaluate_any_context(const AST::Node::Ptr &node)
{
    return evaluate(node, Context::any);
}

AST::Node::Ptr ExpressionEvaluation::evaluate_node_at(const AST::Node::Ptr &node,
                                                      std::uint64_t width)
{
    if(node && is_context_operator(node) && width <= max_width) {
        SizedExpression sized(*this);
        SizedExpression::Type own;
        if(sized.type_of(node, own)) {
            if(own.is_real) {
                return real_constant(sized, node);
            }
            SizedExpression::Type type = own;
            type.width = std::max(type.width, width);
            SizedExpression::Value value;
            if(!sized.value_of(node, type, own, value)) {
                return nullptr;
            }
            return constant(type, value.at, sized.has_unsized(), node, sized.base_of(node));
        }
    }
    return evaluate(node, Context::assigned);
}

AST::Node::Ptr ExpressionEvaluation::evaluate(const AST::Node::Ptr &node, Context context)
{
    if(!node) {
        return nullptr;
    }
    if(node->is_node_category(AST::NodeType::Operator) &&
       UnbasedUnsized::is_comparison(node->get_node_type())) {
        // A comparison gives its operands their width: its value is the
        // same in every context.
        SizedExpression sized(*this);
        bool result = false;
        SizedExpression::Type type;
        const auto &op = AST::cast_to<AST::Operator>(node);
        if(sized.type_of(op->get_left(), type) && sized.type_of(op->get_right(), type)) {
            if(!sized.compare(op, result)) {
                return nullptr;
            }
            return std::make_shared<AST::IntConstN>(2, 1, false, mpz_class(result ? 1 : 0),
                                                    node->get_filename(), node->get_line());
        }
    } else if(is_context_operator(node)) {
        SizedExpression sized(*this);
        SizedExpression::Type type;
        if(sized.type_of(node, type)) {
            // A real has the same value in every context.
            if(type.is_real) {
                return real_constant(sized, node);
            }
            SizedExpression::Value value;
            if(!sized.value_of(node, type, type, value)) {
                return nullptr;
            }
            const int base = sized.base_of(node);
            const bool unsized = sized.has_unsized();
            if(context == Context::self) {
                return constant(type, value.at, unsized, node, base);
            }
            // An expression of the type of an integer becomes the plain
            // number that computes the same integer in every context.
            if(unsized && type.width == 32 && type.is_signed && value.congruent &&
               SizedExpression::bits_of(value.integer) < 32) {
                return std::make_shared<AST::IntConstN>(10, -1, false, value.integer,
                                                        node->get_filename(), node->get_line());
            }
            if(sized.is_exact(value)) {
                return constant(type, value.at, unsized, node, base);
            }
            if(context == Context::any) {
                return nullptr;
            }
            // Assigned to a destination of an unknown width: the integer
            // computed, in a constant wide enough to hold it.
            if(value.congruent) {
                SizedExpression::Type wide = type;
                wide.is_signed = type.is_signed || value.integer < 0;
                wide.width = std::max(type.width, SizedExpression::bits_of(value.integer) +
                                                      (wide.is_signed ? 1 : 0));
                return constant(wide, value.integer, false, node, base);
            }
            // '1 sets every bit of a width that is not known here (§5.7.1).
            if(UnbasedUnsized::contains(node)) {
                return nullptr;
            }
            return constant(type, value.at, unsized, node, base);
        }
    }
    return evaluate_grown(node);
}

AST::Node::Ptr ExpressionEvaluation::real_constant(SizedExpression &sized,
                                                   const AST::Node::Ptr &node)
{
    double value = 0.0;
    if(!sized.real_of(node, value)) {
        // Infinite, not a number, or not constant: left as written.
        return nullptr;
    }
    return std::make_shared<AST::FloatConst>(value, node->get_filename(), node->get_line());
}

bool ExpressionEvaluation::returns_real(const AST::FunctionCall::Ptr &call) const
{
    if(call->get_hier()) {
        return false;
    }
    const auto function = m_function_map.find(call->get_name());
    return function != m_function_map.end() && function->second &&
           ParamValue::is_real(AST::cast_to<AST::DataType>(function->second->get_return_type()));
}

bool ExpressionEvaluation::decided_by_first(AST::NodeType operation, const AST::Node::Ptr &operand)
{
    const AST::Node::Ptr first = ParamValue::as_condition(operand);
    if(!first || !first->is_node_type(AST::NodeType::IntConstN)) {
        return false;
    }
    const bool is_true = AST::cast_to<AST::IntConstN>(first)->get_value() != 0;
    return (operation == AST::NodeType::Land && !is_true) ||
           (operation == AST::NodeType::Lor && is_true);
}

bool ExpressionEvaluation::return_type(const AST::FunctionCall::Ptr &call, std::uint64_t &width,
                                       bool &is_signed) const
{
    if(call->get_hier()) {
        return false;
    }
    const auto function = m_function_map.find(call->get_name());
    if(function == m_function_map.end() || !function->second) {
        return false;
    }
    return UnbasedUnsized::type_width(function->second->get_return_type(), width, is_signed) &&
           width != 0 && width <= max_width;
}

AST::Node::Ptr ExpressionEvaluation::returned(const AST::FunctionCall::Ptr &call,
                                              const AST::Node::Ptr &value) const
{
    if(!value || !value->is_node_type(AST::NodeType::IntConstN)) {
        return value;
    }
    std::uint64_t width = 0;
    bool is_signed = false;
    if(!return_type(call, width, is_signed)) {
        return value;
    }
    // An unsized value returned as an integer stays the number it is.
    const auto &number = AST::cast_to<AST::IntConstN>(value);
    if(number->get_size() < 0 && width == 32 && is_signed) {
        const auto integer = ParamValue::as_integer(number, call);
        if(integer != number) {
            return integer;
        }
    }
    return ParamValue::to_width(number->get_value(), width, is_signed, call, number->get_base());
}

AST::IntConstN::Ptr ExpressionEvaluation::position_of(const AST::Node::Ptr &node)
{
    const AST::Node::Ptr value = evaluate_node(node);
    if(value && value->is_node_type(AST::NodeType::FloatConst)) {
        mpz_class position;
        if(!as_position(value, position)) {
            return nullptr;
        }
        return std::make_shared<AST::IntConstN>(10, -1, false, position, value->get_filename(),
                                                value->get_line());
    }
    return value && value->is_node_type(AST::NodeType::IntConstN)
               ? AST::cast_to<AST::IntConstN>(value)
               : nullptr;
}

AST::Node::Ptr ExpressionEvaluation::evaluate_operand(const AST::Node::Ptr &node)
{
    return node && is_context_operator(node) ? evaluate_grown(node) : evaluate_node(node);
}

AST::Node::Ptr ExpressionEvaluation::evaluate_grown(const AST::Node::Ptr &node)
{
    if(node) {
        if(node->is_node_type(AST::NodeType::Cond)) {
            AST::Cond::Ptr cond_node = AST::cast_to<AST::Cond>(node);
            AST::Node::Ptr cond_value = evaluate_node(cond_node->get_cond());
            // An operand that is not selected and holds a call is not
            // evaluated (IEEE 1800-2017 §11.4.11) when the result is known
            // without it: a real value selected is the result as it is, and
            // a selected operand without a value leaves the expression as
            // written. Otherwise its type is not known here, and an integer
            // result takes its width from it: the operand is evaluated.
            if(cond_value && cond_value->is_node_type(AST::NodeType::IntConstN)) {
                const bool first = AST::cast_to<AST::IntConstN>(cond_value)->get_value() != 0;
                if(has_call(first ? cond_node->get_right() : cond_node->get_left())) {
                    const AST::Node::Ptr selected =
                        evaluate_operand(first ? cond_node->get_left() : cond_node->get_right());
                    if(!selected || selected->is_node_type(AST::NodeType::FloatConst)) {
                        return selected;
                    }
                }
            }
            AST::Node::Ptr cond_true = evaluate_operand(cond_node->get_left());
            AST::Node::Ptr cond_false = evaluate_operand(cond_node->get_right());
            return evaluate_constant_node(AST::NodeType::Cond, cond_value, cond_true, cond_false);
        } else if(node->is_node_category(AST::NodeType::UnaryOperator)) {
            AST::UnaryOperator::Ptr unary_node = AST::cast_to<AST::UnaryOperator>(node);
            AST::Node::Ptr right = is_context_operator(node)
                                       ? evaluate_operand(unary_node->get_right())
                                       : evaluate_node(unary_node->get_right());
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
            // The operands of a logical operator are self-determined, and
            // so is the right operand of a shift or a power (Table 11-21).
            const bool context = is_context_operator(node);
            AST::Node::Ptr left = context ? evaluate_operand(binary_node->get_left())
                                          : evaluate_node(binary_node->get_left());
            // `&&` and `||` do not evaluate a second operand the first one
            // makes useless (IEEE 1800-2017 §11.3.5, §11.4.7): a call in it
            // may not end. The first operand, taken twice, gives the result.
            if(decided_by_first(node->get_node_type(), left) &&
               has_call(binary_node->get_right())) {
                return evaluate_constant_node(binary_node->get_node_type(), left, left);
            }
            AST::Node::Ptr right = context && !is_shift_or_power(node->get_node_type())
                                       ? evaluate_operand(binary_node->get_right())
                                       : evaluate_node(binary_node->get_right());
            return evaluate_constant_node(binary_node->get_node_type(), left, right);
        } else if(node->is_node_type(AST::NodeType::Pointer)) {
            AST::Pointer::Ptr pointer_node = AST::cast_to<AST::Pointer>(node);
            AST::IntConstN::Ptr var =
                AST::cast_to<AST::IntConstN>(evaluate_node(pointer_node->get_var()));
            AST::IntConstN::Ptr ptr = position_of(pointer_node->get_ptr());
            pointer<AST::IntConstN::Ptr> op;
            return AST::to_node(op(var, ptr));
        } else if(node->is_node_type(AST::NodeType::Partselect)) {
            AST::Partselect::Ptr partselect_node = AST::cast_to<AST::Partselect>(node);
            AST::IntConstN::Ptr var =
                AST::cast_to<AST::IntConstN>(evaluate_node(partselect_node->get_var()));
            AST::IntConstN::Ptr msb = position_of(partselect_node->get_msb());
            AST::IntConstN::Ptr lsb = position_of(partselect_node->get_lsb());
            partselect<AST::IntConstN::Ptr> op;
            return AST::to_node(op(var, msb, lsb));
        } else if(node->is_node_category(AST::NodeType::PartselectIndexed)) {
            AST::PartselectIndexed::Ptr partselect_node =
                AST::cast_to<AST::PartselectIndexed>(node);
            AST::Node::Ptr var = evaluate_node(partselect_node->get_var());
            AST::Node::Ptr index = position_of(partselect_node->get_index());
            AST::Node::Ptr size = position_of(partselect_node->get_size());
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
            // The operand is assigned to that vector: it is evaluated at the
            // wider of the two widths.
            mpz_class width;
            if(!evaluate_position(cast->get_size(), width) || width <= 0 || width > INT32_MAX) {
                return nullptr;
            }
            const AST::Node::Ptr expr =
                evaluate_node_at(cast->get_expr(), width.convert_to<std::uint64_t>());
            mpz_class rounded;
            if(expr && expr->is_node_type(AST::NodeType::FloatConst) &&
               evaluate_integer(expr, rounded)) {
                // A real is rounded, and the integer is signed (§6.12.2,
                // §11.8.1).
                return ParamValue::to_width(rounded, width.convert_to<std::uint64_t>(), true, node,
                                            10);
            }
            if(expr && expr->is_node_type(AST::NodeType::IntConstN)) {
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
                    const std::vector<AST::DataType::Ptr> formals =
                        FunctionEvaluation::formal_types(fcall, m_function_map);
                    std::size_t index = 0;
                    for(const AST::Node::Ptr &farg : *fargs) {
                        // An argument is assigned to its formal (IEEE
                        // 1800-2017 §10.8): a real one converts it, an
                        // integral one gives it its width.
                        const AST::DataType::Ptr type =
                            index < formals.size() ? formals[index] : nullptr;
                        ++index;
                        std::uint64_t width = 0;
                        bool is_signed = false;
                        AST::Node::Ptr resolved;
                        if(ParamValue::is_real(type)) {
                            resolved = evaluate_as_real(farg);
                        } else if(type && UnbasedUnsized::type_width(type, width, is_signed) &&
                                  width != 0 && width <= max_width) {
                            resolved = evaluate_node_at(farg, width);
                        } else {
                            resolved = evaluate_assigned(farg);
                        }
                        if(!resolved) {
                            return nullptr;
                        }
                        fargs_resolved->push_back(resolved);
                    }
                    fcall_copy->set_args(fargs_resolved);
                    return returned(fcall,
                                    FunctionEvaluation().evaluate(fcall_copy, m_function_map));
                }
                return returned(fcall, FunctionEvaluation().evaluate(fcall, m_function_map));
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

    left = lit_left ? nullptr : evaluate_operand(raw_left);
    right = lit_right ? nullptr : evaluate_operand(raw_right);

    // Self-determined, a lone unbased unsized literal is one bit (§5.7.1).
    std::uint64_t width = 1;
    if(lit_left != lit_right) {
        const auto &other = lit_left ? right : left;
        if(!other) {
            return false;
        }
        // Compared with a real, the literal is self-determined, then
        // converted (§11.8.2).
        if(other->is_node_type(AST::NodeType::IntConstN)) {
            const int size = AST::cast_to<AST::IntConstN>(other)->get_size();
            width = size < 0 ? 32 : static_cast<std::uint64_t>(size);
        } else if(!other->is_node_type(AST::NodeType::FloatConst)) {
            return false;
        }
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
        return expression_operator_unary<clog2>(ParamValue::as_integral(args->front()));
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

namespace
{

bool is_real(const AST::Node::Ptr &value)
{
    return value && value->is_node_type(AST::NodeType::FloatConst);
}

} // namespace

AST::Node::Ptr ExpressionEvaluation::evaluate_constant_node(const AST::NodeType operation,
                                                            const AST::Node::Ptr node0)
{
    // A real here is the operand of an operator that does not take reals:
    // the others are evaluated as sized expressions.
    if(is_real(node0)) {
        if(!takes_reals(operation)) {
            throw_refused(operation, node0);
        }
        if(operation != AST::NodeType::Ulnot) {
            return nullptr;
        }
    }
    switch(operation) {
    case AST::NodeType::Uplus:
        return expression_operator_unary<uplus>(node0);
    case AST::NodeType::Uminus:
        return expression_operator_unary<uminus>(node0);
    case AST::NodeType::Ulnot:
        return expression_operator_unary<ulnot>(ParamValue::as_condition(node0));
    case AST::NodeType::Unot:
        return expression_operator_unary<unot>(node0);
    case AST::NodeType::Uand:
        return expression_operator_unary<uand>(node0);
    case AST::NodeType::Unand:
        return expression_operator_unary<unand>(node0);
    case AST::NodeType::Uor:
        return expression_operator_unary<uor>(node0);
    case AST::NodeType::Unor:
        return expression_operator_unary<unor>(node0);
    case AST::NodeType::Uxor:
        return expression_operator_unary<uxor>(node0);
    case AST::NodeType::Uxnor:
        return expression_operator_unary<uxnor>(node0);
    default:
        return nullptr;
    }
}

AST::Node::Ptr ExpressionEvaluation::evaluate_constant_node(const AST::NodeType operation,
                                                            const AST::Node::Ptr node0,
                                                            const AST::Node::Ptr node1)
{
    if(is_real(node0) || is_real(node1)) {
        if(!takes_reals(operation)) {
            throw_refused(operation, is_real(node0) ? node0 : node1);
        }
        // A comparison of reals; an integral operand is converted (§11.8.2).
        if(UnbasedUnsized::is_comparison(operation)) {
            const AST::Node::Ptr left = ParamValue::as_real(node0);
            const AST::Node::Ptr right = ParamValue::as_real(node1);
            bool result = false;
            if(!is_real(left) || !is_real(right) ||
               !SizedExpression::compared(
                   operation, AST::cast_to<AST::FloatConst>(left)->get_value(),
                   AST::cast_to<AST::FloatConst>(right)->get_value(), result)) {
                return nullptr;
            }
            return std::make_shared<AST::IntConstN>(10, 1, false, mpz_class(result ? 1 : 0),
                                                    node0->get_filename(), node0->get_line());
        }
        if(operation != AST::NodeType::Land && operation != AST::NodeType::Lor) {
            return nullptr;
        }
    }
    // A comparison or a logical operator gives one unsigned bit, of real
    // operands too (IEEE 1800-2017 §11.3.1, §11.4.4, §11.4.5, §11.4.7).
    const auto one_bit = [&node0](const AST::Node::Ptr &result) {
        if(result && result->is_node_type(AST::NodeType::FloatConst)) {
            result->set_filename(node0->get_filename());
            result->set_line(node0->get_line());
        }
        return ParamValue::as_condition(result);
    };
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
        return expression_operator_binary<sll>(node0, node1);
    case AST::NodeType::Srl:
        return expression_operator_binary<srl>(node0, node1);
    case AST::NodeType::Sra:
        return expression_operator_binary<sra>(node0, node1);
    case AST::NodeType::LessThan:
        return one_bit(expression_operator_binary<less_than>(node0, node1));
    case AST::NodeType::GreaterThan:
        return one_bit(expression_operator_binary<greater_than>(node0, node1));
    case AST::NodeType::LessEq:
        return one_bit(expression_operator_binary<less_equal>(node0, node1));
    case AST::NodeType::GreaterEq:
        return one_bit(expression_operator_binary<greater_equal>(node0, node1));
    case AST::NodeType::Eq:
        return one_bit(expression_operator_binary<equal>(node0, node1));
    case AST::NodeType::NotEq:
        return one_bit(expression_operator_binary<not_equal>(node0, node1));
    case AST::NodeType::Eql:
        return expression_operator_binary<case_equal>(node0, node1);
    case AST::NodeType::NotEql:
        return expression_operator_binary<case_not_equal>(node0, node1);
    case AST::NodeType::And:
        return expression_operator_binary<bitwise_and>(node0, node1);
    case AST::NodeType::Xor:
        return expression_operator_binary<bitwise_xor>(node0, node1);
    case AST::NodeType::Xnor:
        return expression_operator_binary<bitwise_xnor>(node0, node1);
    case AST::NodeType::Or:
        return expression_operator_binary<bitwise_or>(node0, node1);
    case AST::NodeType::Land:
        return one_bit(expression_operator_binary<logical_and>(ParamValue::as_condition(node0),
                                                               ParamValue::as_condition(node1)));
    case AST::NodeType::Lor:
        return one_bit(expression_operator_binary<logical_or>(ParamValue::as_condition(node0),
                                                              ParamValue::as_condition(node1)));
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
        if(is_real(node1) || is_real(node2)) {
            return nullptr;
        }
        return expression_operator_ternary<ternary>(ParamValue::as_condition(node0), node1, node2);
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
