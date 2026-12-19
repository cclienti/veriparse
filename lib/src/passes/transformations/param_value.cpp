// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/param_value.hpp>
#include <veriparse/passes/transformations/expression_evaluation.hpp>
#include <veriparse/passes/transformations/unbased_unsized.hpp>
#include <veriparse/passes/analysis/dimensions.hpp>
#include <veriparse/logger/logger.hpp>

#include <cmath>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{
namespace ParamValue
{
namespace
{
bool has_packed_dims(const AST::DataType::Ptr &type)
{
    return type->get_packed_dims() && !type->get_packed_dims()->empty();
}

// `int` and `integer`: the type an unsized decimal number already has
// (§5.7.1).
bool is_int(const AST::DataType::Ptr &type)
{
    return (type->is_node_type(AST::NodeType::IntType) ||
            type->is_node_type(AST::NodeType::IntegerType)) &&
           type->get_signing() != AST::DataType::SigningEnum::UNSIGNED;
}

// A type keyword Verilog-1364 does not have: a cast may be written next
// to it.
bool is_sv_keyword_type(const AST::DataType::Ptr &type)
{
    switch(type->get_node_type()) {
    case AST::NodeType::LogicType:
    case AST::NodeType::BitType:
    case AST::NodeType::ByteType:
    case AST::NodeType::ShortintType:
    case AST::NodeType::IntType:
    case AST::NodeType::LongintType:
        return true;
    default:
        return false;
    }
}

// The constant @p node folds to. A concatenation or a replication of sized
// constants is a constant of the summed width, unsigned (§11.4.12).
//
// With @p at_width, the node is the value given to a parameter of that
// width: it is evaluated at the wider of the two (§11.6.1). Without, it is
// self-determined.
AST::IntConstN::Ptr fold(const AST::Node::Ptr &node, std::uint64_t at_width = 0)
{
    if(!node) {
        return nullptr;
    }
    const AST::Node::Ptr folded = at_width != 0
                                      ? ExpressionEvaluation().evaluate_node_at(node, at_width)
                                      : ExpressionEvaluation().evaluate_node(node);
    if(folded && folded->is_node_type(AST::NodeType::IntConstN)) {
        return AST::cast_to<AST::IntConstN>(folded);
    }

    std::vector<AST::IntConstN::Ptr> parts;
    if(node->is_node_category(AST::NodeType::Concat)) {
        const auto &list = AST::cast_to<AST::Concat>(node)->get_list();
        if(!list || list->empty()) {
            return nullptr;
        }
        for(const AST::Node::Ptr &item : *list) {
            parts.push_back(fold(item));
        }
    } else if(node->is_node_type(AST::NodeType::Repeat)) {
        const auto &repeat = AST::cast_to<AST::Repeat>(node);
        mpz_class times;
        if(!ExpressionEvaluation().evaluate_position(repeat->get_times(), times) || times < 1 ||
           times > 65536) {
            return nullptr;
        }
        parts.assign(times.convert_to<std::size_t>(), fold(repeat->get_value()));
    } else {
        return nullptr;
    }

    mpz_class value = 0;
    std::uint64_t width = 0;
    int base = 10;
    for(const AST::IntConstN::Ptr &part : parts) {
        if(!part || part->get_size() <= 0) {
            return nullptr;
        }
        const auto bits = to_width(part->get_value(), part->get_size(), false, node);
        if(!bits) {
            return nullptr;
        }
        value = value * boost::multiprecision::pow(mpz_class(2),
                                                   static_cast<unsigned>(part->get_size())) +
                bits->get_value();
        width += static_cast<std::uint64_t>(part->get_size());
        if(part->get_base() != 10) {
            base = 16;
        }
    }
    return to_width(value, width, false, node, base);
}

// True when @p node reads one of @p names.
bool reads_name(const AST::Node::Ptr &node, const std::set<std::string> &names)
{
    if(!node) {
        return false;
    }
    if(node->is_node_type(AST::NodeType::Identifier)) {
        const auto &identifier = AST::cast_to<AST::Identifier>(node);
        return !identifier->get_hier() && names.count(identifier->get_name()) != 0;
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        if(reads_name(child, names)) {
            return true;
        }
    }
    return false;
}

bool fits_int(const mpz_class &value)
{
    return value >= mpz_class(INT32_MIN) && value <= mpz_class(INT32_MAX);
}
} // namespace

AST::IntConstN::Ptr to_width(const mpz_class &value, std::uint64_t width, bool is_signed,
                             const AST::Node::Ptr &where, int base)
{
    if(width == 0 || width > static_cast<std::uint64_t>(INT32_MAX)) {
        return nullptr;
    }
    const int size = static_cast<int>(width);
    const mpz_class modulus = boost::multiprecision::pow(mpz_class(2), static_cast<unsigned>(size));
    const mpz_class half = modulus / 2;
    mpz_class low = value % modulus;
    if(low < 0) {
        low = low + modulus;
    }
    if(is_signed && low >= half) {
        low = low - modulus;
    }
    return std::make_shared<AST::IntConstN>(base, static_cast<int>(width), is_signed, low,
                                            where->get_filename(), where->get_line());
}

AST::IntConstN::Ptr as_integer(const AST::IntConstN::Ptr &number, const AST::Node::Ptr &where)
{
    if(!fits_int(number->get_value())) {
        return number;
    }
    if(number->get_value() < 0) {
        return to_width(number->get_value(), 32, true, where, 16);
    }
    return std::make_shared<AST::IntConstN>(10, -1, false, number->get_value(),
                                            where->get_filename(), where->get_line());
}

bool is_real(const AST::DataType::Ptr &type)
{
    return type && (type->is_node_type(AST::NodeType::RealType) ||
                    type->is_node_type(AST::NodeType::ShortrealType) ||
                    type->is_node_type(AST::NodeType::RealtimeType));
}

AST::Node::Ptr as_real(const AST::Node::Ptr &value)
{
    if(!value || !value->is_node_type(AST::NodeType::IntConstN)) {
        return value;
    }
    return std::make_shared<AST::FloatConst>(
        AST::cast_to<AST::IntConstN>(value)->get_value().convert_to<double>(),
        value->get_filename(), value->get_line());
}

AST::Node::Ptr as_integral(const AST::Node::Ptr &value)
{
    if(!value || !value->is_node_type(AST::NodeType::FloatConst)) {
        return value;
    }
    const double real = AST::cast_to<AST::FloatConst>(value)->get_value();
    if(!std::isfinite(real)) {
        return value;
    }
    return as_integer(std::make_shared<AST::IntConstN>(10, -1, false, mpz_class(std::round(real)),
                                                       value->get_filename(), value->get_line()),
                      value);
}

namespace
{
/// Every declaration under @p node.
void gather_declarations(const AST::Node::Ptr &node, std::vector<AST::Declaration::Ptr> &decls)
{
    if(!node) {
        return;
    }
    if(node->is_node_category(AST::NodeType::Declaration)) {
        decls.push_back(AST::cast_to<AST::Declaration>(node));
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        gather_declarations(child, decls);
    }
}

/// A real type, or one named by a typedef of a real type in @p names.
bool is_real_type(const AST::DataType::Ptr &type, const std::set<std::string> &names)
{
    if(is_real(type)) {
        return true;
    }
    if(!type || !type->is_node_type(AST::NodeType::NamedType)) {
        return false;
    }
    const auto &named = AST::cast_to<AST::NamedType>(type);
    return (!named->get_scope() || named->get_scope()->empty()) &&
           names.count(named->get_name()) != 0;
}
} // namespace

std::set<std::string> real_names(const AST::Node::Ptr &node)
{
    std::vector<AST::Declaration::Ptr> decls;
    gather_declarations(node, decls);
    // A typedef is a declaration too: a name of a real type makes real
    // what it declares, through any chain of typedefs.
    std::set<std::string> names;
    bool grown = true;
    while(grown) {
        grown = false;
        for(const AST::Declaration::Ptr &decl : decls) {
            if(!names.count(decl->get_name()) && is_real_type(decl->get_type(), names)) {
                names.insert(decl->get_name());
                grown = true;
            }
        }
    }
    return names;
}

namespace
{
/// The system functions that return a real (IEEE 1800-2017 §20.3, §20.5,
/// §20.8).
bool returns_real(const std::string &syscall)
{
    static const std::set<std::string> real_calls = {"itor",     "bitstoreal", "bitstoshortreal",
                                                     "realtime", "ln",         "log10",
                                                     "exp",      "sqrt",       "pow",
                                                     "floor",    "ceil",       "sin",
                                                     "cos",      "tan",        "asin",
                                                     "acos",     "atan",       "atan2",
                                                     "hypot",    "sinh",       "cosh",
                                                     "tanh",     "asinh",      "acosh",
                                                     "atanh"};
    const std::string name = !syscall.empty() && syscall[0] == '$' ? syscall.substr(1) : syscall;
    return real_calls.count(name) != 0;
}
} // namespace

bool is_real_expression(const AST::Node::Ptr &expr, const std::set<std::string> &names,
                        const Analysis::Module::FunctionMap &functions)
{
    if(!expr) {
        return false;
    }
    const auto real = [&](const AST::Node::Ptr &operand) {
        return is_real_expression(operand, names, functions);
    };
    switch(expr->get_node_type()) {
    case AST::NodeType::FloatConst:
        return true;
    case AST::NodeType::Identifier: {
        const auto &identifier = AST::cast_to<AST::Identifier>(expr);
        return !identifier->get_hier() && !identifier->get_scope() &&
               names.count(identifier->get_name()) != 0;
    }
    case AST::NodeType::FunctionCall: {
        const auto &call = AST::cast_to<AST::FunctionCall>(expr);
        if(call->get_hier()) {
            return false;
        }
        const auto function = functions.find(call->get_name());
        return function != functions.end() && function->second &&
               is_real_type(function->second->get_return_type(), names);
    }
    case AST::NodeType::SystemCall:
        return returns_real(AST::cast_to<AST::SystemCall>(expr)->get_syscall());
    case AST::NodeType::TypeCast:
        return is_real_type(AST::cast_to<AST::TypeCast>(expr)->get_target(), names);
    case AST::NodeType::ConstCast:
        return real(AST::cast_to<AST::ConstCast>(expr)->get_expr());
    case AST::NodeType::Uplus:
    case AST::NodeType::Uminus:
        return real(AST::cast_to<AST::UnaryOperator>(expr)->get_right());
    case AST::NodeType::Plus:
    case AST::NodeType::Minus:
    case AST::NodeType::Times:
    case AST::NodeType::Divide:
    case AST::NodeType::Power:
    case AST::NodeType::Cond: {
        const auto &op = AST::cast_to<AST::Operator>(expr);
        return real(op->get_left()) || real(op->get_right());
    }
    default:
        // A comparison, a logical, bitwise or shift operator, a reduction,
        // a concatenation, a select and an integral cast are integral.
        return false;
    }
}

AST::Node::Ptr integral_operand(const AST::Node::Ptr &expr, const std::set<std::string> &names,
                                const Analysis::Module::FunctionMap &functions,
                                const std::string &target)
{
    if(!is_real_expression(expr, names, functions)) {
        return expr;
    }
    const AST::Node::Ptr rounded = as_integral(ExpressionEvaluation(functions).evaluate_node(expr));
    if(rounded && rounded->is_node_type(AST::NodeType::IntConstN)) {
        return rounded;
    }
    LOG_ERROR_N(expr) << target
                      << ": its real value is not a constant here, and a size cast does not "
                         "convert a real (IEEE 1800-2017 §6.24.1)";
    return nullptr;
}

AST::Node::Ptr as_condition(const AST::Node::Ptr &value)
{
    if(!value || !value->is_node_type(AST::NodeType::FloatConst)) {
        return value;
    }
    const bool is_true = AST::cast_to<AST::FloatConst>(value)->get_value() != 0.0;
    return std::make_shared<AST::IntConstN>(2, 1, false, mpz_class(is_true ? 1 : 0),
                                            value->get_filename(), value->get_line());
}

bool convert(const AST::Param::Ptr &param, const std::set<std::string> &kept,
             const Analysis::Module::FunctionMap &functions, const std::set<std::string> &reals)
{
    if(!param || !param->get_value() || !param->get_value()->is_node_type(AST::NodeType::Rvalue)) {
        return false;
    }
    if(param->get_unpacked_dims() && !param->get_unpacked_dims()->empty()) {
        return false;
    }
    const auto &rvalue = AST::cast_to<AST::Rvalue>(param->get_value());
    const AST::Node::Ptr var = rvalue->get_var();
    const auto &type = param->get_type();
    if(!var || !type) {
        return false;
    }

    // No type and no range: the parameter has the type of its value
    // (§6.20.2), which is self-determined. A sized value is inlined as that
    // constant, so the context it lands in cannot widen the expression. A
    // signing alone (`parameter signed P`) keeps the width and gives the
    // sign.
    if(type->is_node_type(AST::NodeType::ImplicitType) && !has_packed_dims(type)) {
        const AST::IntConstN::Ptr value = fold(var);
        if(value && value->get_size() > 0) {
            const bool is_signed =
                type->get_signing() == AST::DataType::SigningEnum::SIGNED || value->get_sign();
            rvalue->set_var(
                to_width(value->get_value(), value->get_size(), is_signed, var, value->get_base()));
        } else if(value && value->get_size() < 0 &&
                  type->get_signing() != AST::DataType::SigningEnum::UNSIGNED) {
            // An unsized value: the parameter has its type, an integer
            // unless the number is written with a base and no `s`
            // (§5.7.1), which makes it unsigned.
            if(value->get_sign() || value->get_base() == 10) {
                rvalue->set_var(as_integer(value, var));
            }
        }
        return false;
    }

    // The value of a real parameter is self-determined, then converted.
    if(is_real(type)) {
        const AST::IntConstN::Ptr value = fold(var);
        if(value) {
            rvalue->set_var(as_real(value));
            return false;
        }
        // A value that reads a parameter kept, or calls a function
        // evaluated later: the cast to the parameter's type converts it
        // where it is inlined.
        if(!var->is_node_category(AST::NodeType::Constant) &&
           !var->is_node_category(AST::NodeType::Cast) &&
           !is_real_expression(var, reals, functions)) {
            auto cast = std::make_shared<AST::TypeCast>(var->get_filename(), var->get_line());
            cast->set_target(AST::cast_to<AST::DataType>(type->clone()));
            cast->set_expr(var);
            rvalue->set_var(cast);
        }
        return false;
    }

    std::uint64_t width = 0;
    std::uint64_t base_width = 0;
    bool is_signed = false;
    if(!Analysis::Dimensions::integral_base(type, base_width, is_signed)) {
        return false;
    }

    // The value is assigned to the parameter: it is evaluated at the wider
    // of its own width and the parameter's.
    const bool has_width = UnbasedUnsized::type_width(type, width, is_signed);
    AST::IntConstN::Ptr number = fold(var, has_width ? width : 0);
    if(!number) {
        const AST::Node::Ptr rounded = as_integral(ExpressionEvaluation().evaluate_node(var));
        if(rounded && rounded->is_node_type(AST::NodeType::IntConstN)) {
            number = AST::cast_to<AST::IntConstN>(rounded);
        }
    }
    if(!number && is_int(type) && !functions.empty()) {
        // No cast is written for an integer: a call that returns a real is
        // evaluated here, and the integer holds it rounded.
        const AST::Node::Ptr value = ExpressionEvaluation(functions).evaluate_node(var);
        mpz_class rounded;
        if(value && value->is_node_type(AST::NodeType::FloatConst) &&
           ExpressionEvaluation().evaluate_integer(value, rounded)) {
            number = std::make_shared<AST::IntConstN>(10, -1, false, rounded, var->get_filename(),
                                                      var->get_line());
        }
    }

    if(number && has_width) {
        if(is_int(type) && number->get_size() < 0 && fits_int(number->get_value())) {
            rvalue->set_var(as_integer(number, var));
            return false;
        }
        const auto sized = to_width(number->get_value(), width, is_signed, var, number->get_base());
        if(sized) {
            rvalue->set_var(sized);
        }
        return false;
    }

    // The value or the range does not fold here: one of them reads a
    // parameter that is kept, or calls a function evaluated later. A
    // literal that does not fold (x, z, a string) is left to the
    // declaration's own conversion rules.
    if((!number && var->is_node_category(AST::NodeType::Constant)) || is_int(type)) {
        return false;
    }
    // Already cast to the parameter's type, to size its unbased unsized
    // literals.
    if(var->is_node_category(AST::NodeType::Cast)) {
        return false;
    }
    if(is_sv_keyword_type(type) && !is_real_expression(var, reals, functions)) {
        AST::Node::Ptr cast = UnbasedUnsized::cast_to_type(var, type);
        if(cast) {
            // A size cast keeps the sign of its operand (§6.24.1): an
            // unsigned type is stated too.
            if(!is_signed) {
                cast = std::make_shared<AST::SigningCast>(cast,
                                                          AST::SigningCast::SigningEnum::UNSIGNED,
                                                          var->get_filename(), var->get_line());
            }
            rvalue->set_var(cast);
            return false;
        }
    }
    // The value or the range reads a parameter that is kept and no cast
    // can be written: the declaration does the conversion, where it stands.
    // Any other name (a genvar, a parameter inlined later) gets its value
    // in a later pass, which needs this one inlined.
    if(reads_name(var, kept) || reads_name(type, kept)) {
        return true;
    }
    LOG_WARNING_N(param)
        << "parameter '" << param->get_name()
        << "': its value or its range is not constant here; it is inlined as written, "
           "without the conversion to the parameter's type "
           "(IEEE 1800-2017 §6.20.2)";
    return false;
}

} // namespace ParamValue
} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
