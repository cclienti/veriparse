// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/declared_types.hpp>
#include <veriparse/passes/transformations/param_value.hpp>
#include <veriparse/passes/transformations/unbased_unsized.hpp>
#include <cmath>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

void DeclaredTypes::clear()
{
    m_types.clear();
    m_ambiguous.clear();
    m_unknown_width.clear();
}

void DeclaredTypes::record(const std::string &name, const Type &type)
{
    if(m_ambiguous.count(name) != 0) {
        return;
    }
    const auto known = m_types.find(name);
    if(known == m_types.end()) {
        m_types.emplace(name, type);
    } else if(known->second.width != type.width || known->second.is_signed != type.is_signed ||
              known->second.is_real != type.is_real || known->second.is_single != type.is_single) {
        // Two declarations of one name are in two scopes: which one a
        // reference binds to is not known here.
        exclude(name);
    }
}

void DeclaredTypes::exclude(const std::string &name)
{
    m_types.erase(name);
    m_ambiguous.insert(name);
}

bool DeclaredTypes::type_of(const AST::DataType::Ptr &declared, Type &type)
{
    type = Type{0, false};
    if(!declared) {
        return false;
    }
    type.is_real = ParamValue::is_real(declared);
    type.is_single = declared->is_node_type(AST::NodeType::ShortrealType);
    return type.is_real ||
           (UnbasedUnsized::type_width(declared, type.width, type.is_signed) && type.width != 0);
}

void DeclaredTypes::collect(const AST::Node::Ptr &node)
{
    if(!node) {
        return;
    }
    if(node->is_node_category(AST::NodeType::Declaration)) {
        const auto &decl = AST::cast_to<AST::Declaration>(node);
        Type type{0, false};
        const bool unpacked = decl->get_unpacked_dims() && !decl->get_unpacked_dims()->empty();
        if((node->is_node_category(AST::NodeType::Var) ||
            node->is_node_category(AST::NodeType::Net)) &&
           !unpacked && type_of(decl->get_type(), type)) {
            record(decl->get_name(), type);
        } else {
            exclude(decl->get_name());
            const AST::DataType::Ptr &declared = decl->get_type();
            if((node->is_node_category(AST::NodeType::Var) ||
                node->is_node_category(AST::NodeType::Net)) &&
               !unpacked && !type.is_real && declared && declared->get_packed_dims() &&
               !declared->get_packed_dims()->empty()) {
                m_unknown_width.insert(decl->get_name());
            }
        }
    } else if(node->is_node_type(AST::NodeType::Genvar)) {
        // A genvar is an integer (IEEE 1800-2017 §27.4).
        record(AST::cast_to<AST::Genvar>(node)->get_name(), Type{32, true});
    } else if(node->is_node_type(AST::NodeType::ForStatement)) {
        // A loop variable declared in the header (`for (int i = 0; ...)`)
        // has no declaration node: it is an integer, as a genvar is.
        const auto &loop = AST::cast_to<AST::ForStatement>(node);
        const AST::BlockingSubstitution::Ptr pre = loop->get_pre();
        const AST::Node::Ptr var = pre && pre->get_left() ? pre->get_left()->get_var() : nullptr;
        if(loop->get_var_decl() != AST::ForStatement::Var_declEnum::NONE && var &&
           var->is_node_type(AST::NodeType::Identifier)) {
            record(AST::cast_to<AST::Identifier>(var)->get_name(), Type{32, true});
        }
    } else if(node->is_node_type(AST::NodeType::Function)) {
        // A function names its return variable, of another type.
        exclude(AST::cast_to<AST::Function>(node)->get_name());
    } else if(node->is_node_type(AST::NodeType::Task)) {
        exclude(AST::cast_to<AST::Task>(node)->get_name());
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        collect(child);
    }
}

void DeclaredTypes::set(const std::string &name, const Type &type)
{
    m_ambiguous.erase(name);
    m_unknown_width.erase(name);
    m_types[name] = type;
}

const DeclaredTypes::Type *DeclaredTypes::find(const std::string &name) const
{
    const auto known = m_types.find(name);
    return known == m_types.end() || known->second.is_real ? nullptr : &known->second;
}

bool DeclaredTypes::is_single(const std::string &name) const
{
    const auto known = m_types.find(name);
    return known != m_types.end() && known->second.is_single;
}

bool DeclaredTypes::is_real(const std::string &name) const
{
    const auto known = m_types.find(name);
    return known != m_types.end() && known->second.is_real;
}

bool DeclaredTypes::has_unknown_width(const std::string &name) const
{
    return m_unknown_width.count(name) != 0;
}

AST::Node::Ptr DeclaredTypes::held(const AST::Node::Ptr &value, const Type &type)
{
    if(!value) {
        return value;
    }
    mpz_class integer;
    int base = 10;
    if(value->is_node_type(AST::NodeType::IntConstN)) {
        const auto &number = AST::cast_to<AST::IntConstN>(value);
        integer = number->get_value();
        base = number->get_base();
    } else if(value->is_node_type(AST::NodeType::FloatConst)) {
        // A real assigned to an integral variable is rounded to the nearest
        // integer, away from zero on a tie (IEEE 1800-2017 §6.12.1).
        const double real = AST::cast_to<AST::FloatConst>(value)->get_value();
        if(!std::isfinite(real)) {
            return nullptr;
        }
        integer = mpz_class(std::round(real));
    } else {
        return value;
    }
    const AST::IntConstN::Ptr sized =
        ParamValue::to_width(integer, type.width, type.is_signed, value, base);
    if(!sized) {
        return value;
    }
    return type.is_integer() ? ParamValue::as_integer(sized, value) : sized;
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
