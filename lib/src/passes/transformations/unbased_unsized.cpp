// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/unbased_unsized.hpp>
#include <veriparse/passes/analysis/dimensions.hpp>
#include <veriparse/passes/transformations/expression_evaluation.hpp>
#include <veriparse/passes/transformations/expression_operators.hpp>
#include <veriparse/logger/logger.hpp>
#include <veriparse/misc/bignum.hpp>
#include <veriparse/misc/math.hpp>

#include <cstdint>
#include <string>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{
namespace UnbasedUnsized
{

namespace
{

AST::Node::Ptr unsized_number(std::uint64_t value, const AST::Node::Ptr &where)
{
    return std::make_shared<AST::IntConstN>(10, -1, false, Misc::Math::u64_to_mpz(value),
                                            where->get_filename(), where->get_line());
}

// Width of one packed range as an expression: |left - right| + 1, folded to a
// number when both bounds fold.
AST::Node::Ptr range_width_expr(const AST::Dimension::Ptr &dim)
{
    if(!dim || !dim->is_node_type(AST::NodeType::RangeDim)) {
        return nullptr;
    }
    const auto range = AST::cast_to<AST::RangeDim>(dim);
    const auto &left = range->get_left();
    const auto &right = range->get_right();
    if(!left || !right) {
        return nullptr;
    }

    mpz_class l, r;
    if(ExpressionEvaluation().evaluate_position(left, l) &&
       ExpressionEvaluation().evaluate_position(right, r)) {
        const mpz_class width = (l > r ? l - r : r - l) + 1;
        return std::make_shared<AST::IntConstN>(10, -1, false, width, dim->get_filename(),
                                                dim->get_line());
    }

    const auto &fn = dim->get_filename();
    const auto ln = dim->get_line();
    auto one = [&]() { return unsized_number(1, dim); };
    auto down = std::make_shared<AST::Plus>(
        std::make_shared<AST::Minus>(left->clone(), right->clone(), fn, ln), one(), fn, ln);
    auto up = std::make_shared<AST::Plus>(
        std::make_shared<AST::Minus>(right->clone(), left->clone(), fn, ln), one(), fn, ln);
    return std::make_shared<AST::Cond>(
        std::make_shared<AST::GreaterEq>(left->clone(), right->clone(), fn, ln), down, up, fn, ln);
}

// Width of an integral type as an expression over its packed ranges, for a
// range that does not fold yet (a genvar, a parameter inlined later).
AST::Node::Ptr width_expr(const AST::DataType::Ptr &type, std::uint64_t base_width)
{
    AST::Node::Ptr width = unsized_number(base_width, type);
    const auto &dims = type->get_packed_dims();
    if(dims) {
        for(const auto &dim : *dims) {
            auto dim_width = range_width_expr(dim);
            if(!dim_width) {
                return nullptr;
            }
            width = std::make_shared<AST::Times>(width, dim_width, type->get_filename(),
                                                 type->get_line());
        }
    }
    return width;
}

// True when @p expr is unsigned by its form (IEEE 1800-2017 §11.8.1): an
// unsigned number, a concatenation, an operator that gives one bit, an
// unsigned cast, or an operator one of whose operands is unsigned. A name is
// not looked up.
bool unsigned_by_form(const AST::Node::Ptr &expr)
{
    if(!expr) {
        return false;
    }
    switch(expr->get_node_type()) {
    case AST::NodeType::Uplus:
    case AST::NodeType::Uminus:
    case AST::NodeType::Unot:
        return unsigned_by_form(AST::cast_to<AST::UnaryOperator>(expr)->get_right());
    case AST::NodeType::Plus:
    case AST::NodeType::Minus:
    case AST::NodeType::Times:
    case AST::NodeType::Divide:
    case AST::NodeType::Mod:
    case AST::NodeType::And:
    case AST::NodeType::Or:
    case AST::NodeType::Xor:
    case AST::NodeType::Xnor: {
        const auto &op = AST::cast_to<AST::Operator>(expr);
        return unsigned_by_form(op->get_left()) || unsigned_by_form(op->get_right());
    }
    case AST::NodeType::Power:
    case AST::NodeType::Sll:
    case AST::NodeType::Srl:
    case AST::NodeType::Sra:
        return unsigned_by_form(AST::cast_to<AST::Operator>(expr)->get_left());
    case AST::NodeType::Cond: {
        const auto &cond = AST::cast_to<AST::Cond>(expr);
        return unsigned_by_form(cond->get_left()) || unsigned_by_form(cond->get_right());
    }
    case AST::NodeType::IntConstN: {
        // An unsized decimal number is signed, as one with `s` (§5.7.1).
        const auto &number = AST::cast_to<AST::IntConstN>(expr);
        return !number->get_sign() && (number->get_size() >= 0 || number->get_base() != 10);
    }
    case AST::NodeType::UnbasedUnsizedConst:
    case AST::NodeType::Concat:
    case AST::NodeType::Repeat:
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
    case AST::NodeType::SizeCast:
        return unsigned_by_form(AST::cast_to<AST::SizeCast>(expr)->get_expr());
    case AST::NodeType::SigningCast:
        return AST::cast_to<AST::SigningCast>(expr)->get_signing() ==
               AST::SigningCast::SigningEnum::UNSIGNED;
    default:
        return is_comparison(expr->get_node_type());
    }
}

} // namespace

AST::Node::Ptr width_expression(const AST::DataType::Ptr &type, const AST::Node::Ptr &where)
{
    std::uint64_t width = 1;
    bool is_signed = false;
    if(type_width(type, width, is_signed)) {
        return unsized_number(width, where);
    }
    if(!Analysis::Dimensions::integral_base(type, width, is_signed)) {
        return nullptr;
    }
    // [W-1:0] has W bits.
    const auto &dims = type->get_packed_dims();
    if(width == 1 && dims && dims->size() == 1 && dims->front() &&
       dims->front()->is_node_type(AST::NodeType::RangeDim)) {
        const auto range = AST::cast_to<AST::RangeDim>(dims->front());
        mpz_class right;
        mpz_class one;
        if(range->get_left() && range->get_left()->is_node_type(AST::NodeType::Minus) &&
           range->get_right() &&
           ExpressionEvaluation().evaluate_position(range->get_right(), right) && right == 0) {
            const auto left = AST::cast_to<AST::Minus>(range->get_left());
            if(ExpressionEvaluation().evaluate_position(left->get_right(), one) && one == 1) {
                return left->get_left()->clone();
            }
        }
    }
    return width_expr(type, width);
}

bool contains(const AST::Node::Ptr &node)
{
    if(!node) {
        return false;
    }
    if(node->is_node_type(AST::NodeType::UnbasedUnsizedConst)) {
        return true;
    }
    const auto children = node->get_children();
    if(children) {
        for(const auto &child : *children) {
            if(contains(child)) {
                return true;
            }
        }
    }
    return false;
}

bool is_comparison(AST::NodeType type)
{
    switch(type) {
    case AST::NodeType::LessThan:
    case AST::NodeType::GreaterThan:
    case AST::NodeType::LessEq:
    case AST::NodeType::GreaterEq:
    case AST::NodeType::Eq:
    case AST::NodeType::NotEq:
    case AST::NodeType::Eql:
    case AST::NodeType::NotEql:
        return true;
    default:
        return false;
    }
}

bool type_width(const AST::DataType::Ptr &type, std::uint64_t &width, bool &is_signed)
{
    if(!type) {
        width = 1;
        is_signed = false;
        return true;
    }

    std::uint64_t base_width = 1;
    if(!Analysis::Dimensions::integral_base(type, base_width, is_signed)) {
        return false;
    }

    Analysis::Dimensions::DimList dims;
    if(!Analysis::Dimensions::extract_arrays(type->get_packed_dims(),
                                             Analysis::Dimensions::Packing::packed, dims)) {
        return false;
    }

    width = base_width * dims.packed_width();
    return true;
}

AST::Node::Ptr sized(const AST::UnbasedUnsizedConst::Ptr &lit, std::uint64_t width, bool is_signed)
{
    if(!lit || width == 0 || width > static_cast<std::uint64_t>(INT32_MAX)) {
        return nullptr;
    }

    using Value = AST::UnbasedUnsizedConst::ValueEnum;
    const int size = static_cast<int>(width);
    const auto &filename = lit->get_filename();
    const auto line = lit->get_line();

    switch(lit->get_value()) {
    case Value::ZERO:
        return std::make_shared<AST::IntConstN>(10, size, is_signed, mpz_class(0), filename, line);
    case Value::ONE: {
        // A signed constant holds its two's complement value, as the parser
        // builds W'sb1..1; the unsigned one is the same bits read as 2^W - 1.
        const int base = (size % 4 == 0) ? 16 : 2;
        auto ones =
            std::make_shared<AST::IntConstN>(base, size, true, mpz_class(-1), filename, line);
        if(is_signed) {
            return ones;
        }
        auto value = unsigned_fct<AST::IntConstN::Ptr>()(ones);
        value->set_filename(filename);
        value->set_line(line);
        return value;
    }
    case Value::X:
    case Value::Z: {
        const std::string text = std::to_string(size) + (is_signed ? "'sb" : "'b") +
                                 (lit->get_value() == Value::X ? "x" : "z");
        return std::make_shared<AST::IntConst>(text, filename, line);
    }
    }
    return nullptr;
}

AST::Node::Ptr sized_to(const AST::UnbasedUnsizedConst::Ptr &lit, const AST::DataType::Ptr &type)
{
    if(!lit) {
        return nullptr;
    }
    std::uint64_t width = 0;
    bool is_signed = false;
    if(type_width(type, width, is_signed)) {
        return sized(lit, width, is_signed);
    }
    std::uint64_t base_width = 1;
    if(!Analysis::Dimensions::integral_base(type, base_width, is_signed)) {
        return nullptr;
    }
    const auto width_node = width_expr(type, base_width);
    if(!width_node) {
        return nullptr;
    }
    return cast_to_width(width_node, lit->clone(), is_signed);
}

int size_param_value(const AST::Param::Ptr &param)
{
    if(!param) {
        return 0;
    }
    const auto &rvalue = param->get_value();
    if(!rvalue || !rvalue->is_node_type(AST::NodeType::Rvalue)) {
        return 0;
    }
    const auto rv = AST::cast_to<AST::Rvalue>(rvalue);
    const auto &var = rv->get_var();
    if(!contains(var)) {
        return 0;
    }

    const auto &type = param->get_type();
    const bool bare = var->is_node_type(AST::NodeType::UnbasedUnsizedConst);

    // No type, or only a signing: the value is self-determined (§6.20.2), and
    // a lone unbased unsized literal is one bit wide (§5.7.1).
    const bool untyped = !type || (type->is_node_type(AST::NodeType::ImplicitType) &&
                                   (!type->get_packed_dims() || type->get_packed_dims()->empty()));
    if(untyped) {
        if(!bare) {
            LOG_ERROR_N(param) << "parameter '" << param->get_name()
                               << "': an unbased unsized literal inside the value of an untyped "
                                  "parameter takes a width that depends on the whole expression; "
                                  "give the parameter a type or the literal a size "
                                  "(IEEE 1800-2017 §5.7.1, §6.20.2)";
            return 1;
        }
        const bool is_signed = type && type->get_signing() == AST::DataType::SigningEnum::SIGNED;
        rv->set_var(sized(AST::cast_to<AST::UnbasedUnsizedConst>(var), 1, is_signed));
        return 0;
    }

    if(bare) {
        const auto value = sized_to(AST::cast_to<AST::UnbasedUnsizedConst>(var), type);
        if(!value) {
            LOG_ERROR_N(param) << "parameter '" << param->get_name()
                               << "': cannot size its unbased unsized literal value, the width "
                                  "of its type is unknown (IEEE 1800-2017 §5.7.1)";
            return 1;
        }
        rv->set_var(value);
        return 0;
    }

    // A larger expression: cast it whole to the parameter's width, so that the
    // literals inside take that width (§6.24.1) and the value keeps it
    // wherever the parameter is inlined.
    const auto cast = cast_to_type(var, type);
    if(!cast) {
        LOG_ERROR_N(param) << "parameter '" << param->get_name()
                           << "': cannot size the unbased unsized literals of its value, the "
                              "width of its type is unknown (IEEE 1800-2017 §5.7.1)";
        return 1;
    }
    rv->set_var(cast);
    return 0;
}

AST::Node::Ptr cast_to_width(const AST::Node::Ptr &width, const AST::Node::Ptr &expr,
                             bool is_signed)
{
    AST::Node::Ptr cast =
        std::make_shared<AST::SizeCast>(width, expr, expr->get_filename(), expr->get_line());
    // A size cast keeps the sign of its operand (§6.24.1): the sign of the
    // type is stated, unless the operand has it by its form.
    if(is_signed || !unsigned_by_form(expr)) {
        cast =
            std::make_shared<AST::SigningCast>(cast,
                                               is_signed ? AST::SigningCast::SigningEnum::SIGNED
                                                         : AST::SigningCast::SigningEnum::UNSIGNED,
                                               expr->get_filename(), expr->get_line());
    }
    return cast;
}

AST::Node::Ptr cast_to_type(const AST::Node::Ptr &expr, const AST::DataType::Ptr &type)
{
    if(!expr || !type) {
        return nullptr;
    }
    std::uint64_t width = 0;
    bool is_signed = false;
    AST::Node::Ptr width_node;
    if(type_width(type, width, is_signed)) {
        if(width != 0 && width <= static_cast<std::uint64_t>(INT32_MAX)) {
            width_node = unsized_number(width, type);
        }
    } else {
        std::uint64_t base_width = 1;
        if(Analysis::Dimensions::integral_base(type, base_width, is_signed)) {
            width_node = width_expr(type, base_width);
        }
    }
    if(!width_node) {
        return nullptr;
    }
    return cast_to_width(width_node, expr, is_signed);
}

AST::Node::Ptr size_query(const AST::SystemCall::Ptr &query, const AST::Declaration::Ptr &local)
{
    const AST::DataType::Ptr type = local->get_type();
    if(query->get_args()->size() != 1 ||
       (local->get_unpacked_dims() && !local->get_unpacked_dims()->empty())) {
        return nullptr;
    }
    const std::string &name = query->get_syscall();
    const AST::Dimension::ListPtr dims = type ? type->get_packed_dims() : nullptr;
    const std::size_t count = dims ? dims->size() : 0;
    if(name == "bits" || (name == "size" && count <= 1)) {
        return UnbasedUnsized::width_expression(type, AST::to_node(query));
    }
    // The other queries read the bounds of the leftmost dimension (§20.7).
    if(name != "left" && name != "right") {
        return nullptr;
    }
    if(count == 0) {
        std::uint64_t width = 0;
        bool is_signed = false;
        if(!UnbasedUnsized::type_width(type, width, is_signed) || width == 0) {
            return nullptr;
        }
        return std::make_shared<AST::IntConstN>(
            10, -1, true, Misc::Math::u64_to_mpz(name == "left" ? width - 1 : 0),
            query->get_filename(), query->get_line());
    }
    if(!dims->front() || !dims->front()->is_node_type(AST::NodeType::RangeDim)) {
        return nullptr;
    }
    const auto &range = AST::cast_to<AST::RangeDim>(dims->front());
    const AST::Node::Ptr bound = name == "left" ? range->get_left() : range->get_right();
    return bound ? bound->clone() : nullptr;
}

} // namespace UnbasedUnsized
} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
