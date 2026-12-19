// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_PASSES_TRANSFORMATIONS_EXPRESSION_EVALUATION
#define VERIPARSE_PASSES_TRANSFORMATIONS_EXPRESSION_EVALUATION

#include <cstdint>
#include <veriparse/passes/analysis/module.hpp>
#include <veriparse/AST/nodes.hpp>
#include <map>
#include <stdexcept>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

/**
 * An expression the standard does not allow, found while it is evaluated: a
 * real that is not a whole number as a position. The evaluator logs it where
 * it stands and throws; the tool stops there, as no output written past it
 * would mean what the source means.
 */
class IllegalExpression : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

class SizedExpression;

class ExpressionEvaluation
{
public:
    /**
     * Map to replace an identifier by a constant during expression
     * evaluations.
     */
    using ReplaceMap = std::map<std::string, AST::Constant::Ptr>;

    /**
     * Map to get the function that corresponds to the function call
     * found during expression evaluations.
     */
    using FunctionMap = Analysis::Module::FunctionMap;

public:
    /**
     * Construct the ExpressionEvaluation.
     */
    ExpressionEvaluation();

    /**
     * Construct the ExpressionEvaluation and pass a map that
     * will be used to replace identifier node (that match the
     * string name) with the corresponding constant node.
     */
    ExpressionEvaluation(const ReplaceMap &replace_map);

    /**
     * Construct the ExpressionEvaluation and pass a map that
     * will be used to process function call in expressions.
     */
    ExpressionEvaluation(const FunctionMap &function_map);

    /**
     * Construct the ExpressionEvaluation and pass a replace map that
     * will be used to replace identifier node (that match the string
     * name) with the corresponding constant node. A function map is
     * also required to process function call in expressions.
     */
    ExpressionEvaluation(const ReplaceMap &replace_map, const FunctionMap &function_map);

    /**
     * Evaluate node recursively and return a constant node if
     * all parts of the expression are constants, else it
     * returns nullptr.
     *
     * The expression is self-determined (IEEE 1800-2017 §11.6): it is
     * evaluated at its own width. This is the value it has as the operand
     * of a concatenation, as an index, a range bound or a condition.
     */
    AST::Node::Ptr evaluate_node(const AST::Node::Ptr node);

    /**
     * Evaluate the expression as the source of an assignment to a
     * destination of @p width bits: it is evaluated at the wider of its
     * own width and @p width (§11.6.1), and the constant has that width.
     */
    AST::Node::Ptr evaluate_node_at(const AST::Node::Ptr &node, std::uint64_t width);

    /**
     * Evaluate the expression as the source of an assignment whose
     * destination width is not known. The constant is the one of
     * evaluate_any_context() when there is one; otherwise the expression
     * is evaluated as if the destination were wide enough to lose no bit.
     */
    AST::Node::Ptr evaluate_assigned(const AST::Node::Ptr &node);

    /**
     * The constant a real variable holds once assigned the expression: an
     * integral value is evaluated at its own width, then converted (IEEE
     * 1800-2017 §6.12.2, §11.8.2), so `-(8'd200)` gives 56.0. nullptr when
     * the expression has no constant value.
     */
    AST::Node::Ptr evaluate_as_real(const AST::Node::Ptr &node);

    /**
     * Evaluate the expression into a constant that may replace it wherever
     * it stands, or return nullptr.
     *
     * The value of an expression depends on the width and the sign its
     * context gives it (§11.6, §11.8.2): `3'd7 + 3'd1` is 0 in a
     * concatenation and 8 assigned to a byte. A constant is returned only
     * when the value is the same in every context: no operator loses a
     * bit at the expression's own width and no operand is negative.
     */
    AST::Node::Ptr evaluate_any_context(const AST::Node::Ptr &node);

    /**
     * The reads of a constant expression. Each one evaluates @p node and
     * converts the value to what its reader needs, a real included; a reader
     * does not look at the node the value is held in.
     *
     * @return false when @p node has no constant value
     */
    ///@{

    /**
     * A truth value, as a condition reads it: a real is true when it is not
     * 0.0 (IEEE 1800-2017 §11.4.7, §12.4).
     */
    bool evaluate_truth(const AST::Node::Ptr &node, bool &value);

    /**
     * A count, as `repeat` reads it: a real is rounded to the nearest
     * integer, away from zero on a tie (§6.12.2).
     */
    bool evaluate_count(const AST::Node::Ptr &node, mpz_class &value);

    /**
     * The integer an integral variable holds once assigned @p node: a real
     * is rounded as for a count.
     */
    bool evaluate_integer(const AST::Node::Ptr &node, mpz_class &value);

    /**
     * A position: a range bound, an index, a replication count or the size
     * of a cast. A real is accepted when it is a whole number; another one
     * is not an index (§6.12.1).
     *
     * @throw IllegalExpression for a real that is not a whole number
     */
    bool evaluate_position(const AST::Node::Ptr &node, mpz_class &value);

    /**
     * The real a real variable holds once assigned @p node: an integral
     * value is converted (§6.12.2).
     */
    bool evaluate_real(const AST::Node::Ptr &node, double &value);

    ///@}

    /**
     * What a position reads of the constant @p value, as
     * evaluate_position() does.
     *
     * @return false when @p value is no number
     * @throw IllegalExpression for a real that is not a whole number
     */
    static bool as_position(const AST::Node::Ptr &value, mpz_class &position);

    /**
     * True when the value @p first of the first operand of @p operation
     * gives the result alone: a false one for `&&`, a true one for `||`.
     */
    static bool decided_by_first(AST::NodeType operation, const AST::Node::Ptr &first);

    /**
     * Log that the operator @p node is given a real operand it does not
     * take (IEEE 1800-2017 §11.3.1, Table 11-1), and throw.
     *
     * @throw IllegalExpression always
     */
    [[noreturn]] static void refuse_real(const AST::Node::Ptr &node);

    /// True when the function @p call names returns a real.
    bool returns_real(const AST::FunctionCall::Ptr &call) const;

    /**
     * The return type of the function @p call names.
     *
     * @return false when the function is not known here, or its return
     * type has no width known
     */
    bool return_type(const AST::FunctionCall::Ptr &call, std::uint64_t &width,
                     bool &is_signed) const;

private:
    friend class SizedExpression;

    /// The context an expression is evaluated in.
    enum class Context
    {
        self,
        assigned,
        any
    };

    AST::Node::Ptr evaluate(const AST::Node::Ptr &node, Context context);

    /// The real constant @p node, a real expression, evaluates to; nullptr
    /// when it is not constant, infinite or not a number.
    AST::Node::Ptr real_constant(SizedExpression &sized, const AST::Node::Ptr &node);

    /**
     * Evaluate @p node with the width-growing operators: an operator on
     * sized operands returns a constant wide enough for the exact value.
     * Used for the expressions that hold an unsized operand, whose width
     * is not modelled.
     */
    AST::Node::Ptr evaluate_grown(const AST::Node::Ptr &node);

    /**
     * The constant of a position in a select, as evaluate_position() reads
     * it; nullptr when it does not evaluate.
     */
    AST::IntConstN::Ptr position_of(const AST::Node::Ptr &node);

    /**
     * Evaluate an operand that takes its width from the operator around
     * it: with the growing operators when it is such an operator itself,
     * self-determined otherwise.
     */
    AST::Node::Ptr evaluate_operand(const AST::Node::Ptr &node);

    /**
     * The value a call returns: @p value, the one its body assigned,
     * converted to the return type of the function.
     */
    AST::Node::Ptr returned(const AST::FunctionCall::Ptr &call, const AST::Node::Ptr &value) const;

    /**
     * Evaluate both operands of a comparison, an unbased unsized literal
     * operand taking the width of the other one.
     *
     * @return false when an operand does not evaluate
     */
    bool evaluate_comparison_operands(const AST::Operator::Ptr &node, AST::Node::Ptr &left,
                                      AST::Node::Ptr &right);

    /**
     * Evaluate unary system call
     */
    AST::Node::Ptr evaluate_system_call(const std::string &call, const AST::Node::ListPtr args,
                                        const std::string &filename, uint32_t line);

    /**
     * Evaluate unary node
     */
    AST::Node::Ptr evaluate_constant_node(const AST::NodeType operation,
                                          const AST::Node::Ptr node0);

    /**
     * Evaluate binary node
     */
    AST::Node::Ptr evaluate_constant_node(const AST::NodeType operation, const AST::Node::Ptr node0,
                                          const AST::Node::Ptr node1);

    /**
     * Evaluate ternary node
     */
    AST::Node::Ptr evaluate_constant_node(const AST::NodeType operation, const AST::Node::Ptr node0,
                                          const AST::Node::Ptr node1, const AST::Node::Ptr node2);

private:
    const ReplaceMap m_replace_map;
    const FunctionMap m_function_map;
};

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse

#endif
