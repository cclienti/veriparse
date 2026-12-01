// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/unbased_unsized.hpp>
#include <veriparse/passes/analysis/dimensions.hpp>
#include <veriparse/passes/transformations/expression_operators.hpp>
#include <veriparse/logger/logger.hpp>
#include <veriparse/misc/bignum.hpp>

#include <string>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{
namespace UnbasedUnsized
{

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

    if(!var->is_node_type(AST::NodeType::UnbasedUnsizedConst)) {
        LOG_ERROR_N(param) << "parameter '" << param->get_name()
                           << "': an unbased unsized literal inside the value expression takes "
                              "the width of wherever the parameter is used; give it a size "
                              "(IEEE 1800-2017 §5.7.1)";
        return 1;
    }

    const auto lit = AST::cast_to<AST::UnbasedUnsizedConst>(var);
    const auto &type = param->get_type();

    // No type, or only a signing: the value is self-determined (§6.20.2).
    const bool untyped = !type || (type->is_node_type(AST::NodeType::ImplicitType) &&
                                   (!type->get_packed_dims() || type->get_packed_dims()->empty()));

    std::uint64_t width = 0;
    bool is_signed = false;
    if(untyped) {
        width = 1;
        is_signed = type && type->get_signing() == AST::DataType::SigningEnum::SIGNED;
    } else if(!type_width(type, width, is_signed)) {
        LOG_ERROR_N(param) << "parameter '" << param->get_name()
                           << "': cannot size its unbased unsized literal value, the width of "
                              "its type is unknown (IEEE 1800-2017 §5.7.1)";
        return 1;
    }

    if(width == 0 || width > static_cast<std::uint64_t>(INT32_MAX)) {
        LOG_ERROR_N(param) << "parameter '" << param->get_name() << "': invalid width " << width;
        return 1;
    }

    rv->set_var(sized(lit, width, is_signed));
    return 0;
}

} // namespace UnbasedUnsized
} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
