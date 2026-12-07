// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_PASSES_TRANSFORMATIONS_PARAM_VALUE
#define VERIPARSE_PASSES_TRANSFORMATIONS_PARAM_VALUE

#include <veriparse/AST/nodes.hpp>
#include <veriparse/misc/bignum.hpp>

#include <cstdint>
#include <set>
#include <string>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

/**
 * The value a parameter holds (IEEE 1800-2017 §6.20.2, ADR-0026). A parameter
 * declared with a type or a range converts the value it is given to that
 * type; inlining the expression as written instead would move it, with its
 * own width and sign, into every place the parameter is read.
 */
namespace ParamValue
{

/**
 * The @p width-bit constant holding @p value as a vector of that width does:
 * the low bits, read as two's complement when @p is_signed.
 *
 * @param where gives the file and line of the constant.
 * @param base the base the constant is written in.
 * @return nullptr when @p width is 0 or does not fit an int
 */
AST::IntConstN::Ptr to_width(const mpz_class &value, std::uint64_t width, bool is_signed,
                             const AST::Node::Ptr &where, int base = 10);

/**
 * The constant that stands for an integer holding the unsized @p number,
 * where the integer is read. A plain number does, unless it is negative:
 * written `-1` it reads as the negation of 1, which a wider unsigned
 * expression computes at its own width, where the integer is a 32-bit
 * operand extended with zeros (IEEE 1800-2017 §11.8.2). A negative value is
 * written with its 32 bits. A number written with a base (`'h10`) is
 * unsigned, the integer holding it is not: it becomes the plain number.
 *
 * @return @p number itself when its value does not fit an integer
 */
AST::IntConstN::Ptr as_integer(const AST::IntConstN::Ptr &number, const AST::Node::Ptr &where);

/**
 * Give the value of @p param the type of the parameter, so that it keeps
 * that width and sign wherever the parameter is inlined:
 *  - a value that folds becomes the sized constant;
 *  - a value that does not fold yet is cast to the type, when the type is
 *    written with a SystemVerilog keyword (the cast is SystemVerilog too);
 *  - a value or a range that reads a kept parameter, with no cast to write,
 *    is left to the declaration: the parameter must stay declared;
 *  - otherwise the value is left as written, with a warning.
 *
 * An untyped parameter, an `int`/`integer` one given an unsized value, and a
 * non-integral one keep their value: it already has the type.
 *
 * @param kept the names of the parameters that stay declared in the module
 * @return true when the parameter must stay declared and not be inlined
 */
bool convert(const AST::Param::Ptr &param, const std::set<std::string> &kept);

} // namespace ParamValue

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse

#endif
