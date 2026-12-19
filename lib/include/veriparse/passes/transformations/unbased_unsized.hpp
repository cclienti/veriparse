// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_PASSES_TRANSFORMATIONS_UNBASED_UNSIZED
#define VERIPARSE_PASSES_TRANSFORMATIONS_UNBASED_UNSIZED

#include <veriparse/AST/nodes.hpp>

#include <cstdint>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

/**
 * Helpers for the unbased unsized literals '0 / '1 / 'x / 'z (IEEE 1800-2017
 * §5.7.1, ADR-0019). Such a literal takes its width from the context it sits
 * in; moving it to another context, as inlining a parameter or a task
 * argument does, changes its value unless it is first given the width of the
 * context it leaves.
 */
namespace UnbasedUnsized
{

/**
 * @return true when @p node is, or holds, an unbased unsized literal.
 */
bool contains(const AST::Node::Ptr &node);

/**
 * @return true for the relational and equality operators, whose two operands
 * are sized to the wider of the two (§11.6.1).
 */
bool is_comparison(AST::NodeType type);

/**
 * Width and signedness that a declaration of type @p type gives its value:
 * an integral type with constant packed dimensions (§6.11), or no type at all,
 * which leaves the value self-determined — 1 bit, unsigned (§5.7.1, §6.20.2).
 *
 * @return false when the width cannot be computed here (a named type, a
 * non-integral type, a bound that does not fold).
 */
bool type_width(const AST::DataType::Ptr &type, std::uint64_t &width, bool &is_signed);

/**
 * The same width as a tree: a number when it folds, an expression over the
 * packed dimensions otherwise (`W` for `logic [W-1:0]`). The node @p where
 * gives its location.
 *
 * @return nullptr for a type that has no such width
 */
AST::Node::Ptr width_expression(const AST::DataType::Ptr &type, const AST::Node::Ptr &where);

/**
 * What the size query @p query (`$bits`, `$size`, `$left`, `$right`) gives
 * for the declaration @p local, whose type is fixed where it is declared
 * (IEEE 1800-2017 §20.6.2, §20.7).
 *
 * @return nullptr when it is no such query of a packed type
 */
AST::Node::Ptr size_query(const AST::SystemCall::Ptr &query, const AST::Declaration::Ptr &local);

/**
 * The sized literal of @p width bits, every bit set to the value of @p lit:
 * '0 -> W'd0, '1 -> W ones (hex when W is a multiple of 4, binary otherwise;
 * the value -1 when signed), 'x/'z -> W'bx / W'bz (a leading x or z pads to
 * the left, §5.7.1).
 *
 * @return nullptr when @p width is 0 or does not fit an int
 */
AST::Node::Ptr sized(const AST::UnbasedUnsizedConst::Ptr &lit, std::uint64_t width, bool is_signed);

/**
 * @p lit as a value of the integral type @p type: the sized literal when the
 * width folds, a size cast whose width is an expression over the packed
 * ranges otherwise (§6.24.1).
 *
 * @return nullptr when @p type is not integral or has a non-range dimension
 */
AST::Node::Ptr sized_to(const AST::UnbasedUnsizedConst::Ptr &lit, const AST::DataType::Ptr &type);

/**
 * Give a parameter value holding unbased unsized literals the width of the
 * parameter, so that it keeps its value wherever the parameter is inlined:
 * a bare literal becomes the sized literal (sized_to); a larger expression is
 * cast whole to the parameter's width. An untyped parameter sizes a bare
 * literal to one bit and reports a nested one.
 *
 * @return zero on success
 */
int size_param_value(const AST::Param::Ptr &param);

/**
 * @p expr as a value of an integral type of @p width bits and of the sign
 * @p is_signed: `W'(expr)` inside `signed'( )` or `unsigned'( )`, since a
 * size cast keeps the sign of its operand (§6.24.1). The signing cast is
 * left out for an unsigned type when @p expr is unsigned by its form.
 */
AST::Node::Ptr cast_to_width(const AST::Node::Ptr &width, const AST::Node::Ptr &expr,
                             bool is_signed);

/**
 * @p expr as a value of the integral type @p type, by cast_to_width. The
 * width is a number when the packed ranges fold, an expression over them
 * otherwise.
 *
 * @return nullptr when @p type is not integral or has a non-range dimension
 */
AST::Node::Ptr cast_to_type(const AST::Node::Ptr &expr, const AST::DataType::Ptr &type);

} // namespace UnbasedUnsized

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse

#endif
