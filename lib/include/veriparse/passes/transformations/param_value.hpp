// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_PASSES_TRANSFORMATIONS_PARAM_VALUE
#define VERIPARSE_PASSES_TRANSFORMATIONS_PARAM_VALUE

#include <veriparse/passes/analysis/module.hpp>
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
 * True for `real`, `shortreal` and `realtime`.
 */
bool is_real(const AST::DataType::Ptr &type);

/**
 * What a real variable holds once assigned @p value: an integer constant is
 * converted to a real (IEEE 1800-2017 §6.12.1), so that an expression that
 * reads it is computed on reals.
 *
 * @return @p value itself when it is no integer constant
 */
AST::Node::Ptr as_real(const AST::Node::Ptr &value);

/**
 * What an integer holds once assigned @p value: a real constant is rounded
 * to the nearest integer, away from zero on a tie (IEEE 1800-2017 §6.12.1).
 *
 * @return @p value itself when it is no real constant or has no integer
 * value (infinite, not a number)
 */
AST::Node::Ptr as_integral(const AST::Node::Ptr &value);

/**
 * The names declared real under @p node: variables, nets, parameters,
 * the formals of its functions, and the typedefs of a real type, whose
 * names make real what they declare. Each name is one declaration once
 * the inner scopes are resolved.
 */
std::set<std::string> real_names(const AST::Node::Ptr &node);

/**
 * True when @p expr is a real expression (IEEE 1800-2017 §11.8.1): a real
 * literal, a name in @p names, a call that returns a real, a cast to a real
 * type, or an arithmetic operator or a condition that has one as an
 * operand.
 */
bool is_real_expression(const AST::Node::Ptr &expr, const std::set<std::string> &names,
                        const Analysis::Module::FunctionMap &functions);

/**
 * The operand a pass puts under a size cast it writes in place of
 * @p target: @p expr itself when it is integral, the integer that rounds
 * it when it is a real constant (§6.12.2). A size cast pads or truncates
 * an integral value and does not convert a real (§6.24.1).
 *
 * @return nullptr, with an error, when @p expr is real and not constant
 */
AST::Node::Ptr integral_operand(const AST::Node::Ptr &expr, const std::set<std::string> &names,
                                const Analysis::Module::FunctionMap &functions,
                                const std::string &target);

/**
 * What a condition or a logical operator reads of @p value: a real constant
 * is one bit, 0 when it is 0.0 and 1 otherwise (IEEE 1800-2017 §11.4.7,
 * §12.4).
 *
 * @return @p value itself when it is no real constant
 */
AST::Node::Ptr as_condition(const AST::Node::Ptr &value);

/**
 * Give the value of @p param the type of the parameter, so that it keeps
 * that width and sign wherever the parameter is inlined:
 *  - a value that folds becomes the sized constant, or the real one for a
 *    real parameter;
 *  - a value that does not fold yet is cast to the type, when the type is
 *    written with a SystemVerilog keyword (the cast is SystemVerilog too);
 *  - a value or a range that reads a kept parameter, with no cast to write,
 *    is left to the declaration: the parameter must stay declared;
 *  - otherwise the value is left as written, with a warning.
 *
 * An untyped parameter, an `int`/`integer` one given an unsized value, and one
 * of any other type keep their value: it already has the type. An
 * `int`/`integer` one given a call that returns a real is given the integer
 * that rounds it (§6.12.2), as no cast is written for it.
 *
 * @param kept the names of the parameters that stay declared in the module
 * A real value is not cast: a size cast does not convert it (§6.24.1).
 *
 * @param functions the functions of the module, to evaluate such a call
 * @param reals the names declared real in the module
 * @return true when the parameter must stay declared and not be inlined
 */
bool convert(const AST::Param::Ptr &param, const std::set<std::string> &kept,
             const Analysis::Module::FunctionMap &functions = {},
             const std::set<std::string> &reals = {});

} // namespace ParamValue

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse

#endif
