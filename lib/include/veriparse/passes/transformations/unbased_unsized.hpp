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
 * in; moving it to another context, as inlining a parameter does, changes its
 * value unless it is first given the width of the context it leaves.
 */
namespace UnbasedUnsized
{

/**
 * @return true when @p node is, or holds, an unbased unsized literal.
 */
bool contains(const AST::Node::Ptr &node);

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
 * The sized literal of @p width bits, every bit set to the value of @p lit:
 * '0 -> W'd0, '1 -> W ones (hex when W is a multiple of 4, binary otherwise;
 * the value -1 when signed), 'x/'z -> W'bx / W'bz (a leading x or z pads to
 * the left, §5.7.1).
 */
AST::Node::Ptr sized(const AST::UnbasedUnsizedConst::Ptr &lit, std::uint64_t width, bool is_signed);

/**
 * Give an unbased unsized literal parameter value the width of the parameter,
 * so that it keeps its value wherever the parameter is inlined: the sized
 * literal of that width. A width that cannot be computed, or a literal nested
 * in a larger value expression, is reported.
 *
 * @return zero on success
 */
int size_param_value(const AST::Param::Ptr &param);

} // namespace UnbasedUnsized

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse

#endif
