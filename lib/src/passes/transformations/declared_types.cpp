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
}

void DeclaredTypes::record(const std::string &name, const Type &type)
{
    if(m_ambiguous.count(name) != 0) {
        return;
    }
    const auto known = m_types.find(name);
    if(known == m_types.end()) {
        m_types.emplace(name, type);
    } else if(known->second.width != type.width || known->second.is_signed != type.is_signed) {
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

namespace
{
// True when @p node holds a whole module, with every declaration its
// names can bind to.
bool holds_module(const AST::Node::Ptr &node)
{
    if(!node) {
        return false;
    }
    switch(node->get_node_type()) {
    case AST::NodeType::Source:
    case AST::NodeType::Description:
    case AST::NodeType::Module:
        return true;
    default:
        return false;
    }
}
} // namespace

void DeclaredTypes::collect(const AST::Node::Ptr &node)
{
    m_whole = holds_module(node);
    collect(node, 0);
}

void DeclaredTypes::collect_renamed(const AST::Node::Ptr &node) { collect(node, 0); }

void DeclaredTypes::collect(const AST::Node::Ptr &node, unsigned depth)
{
    if(!node) {
        return;
    }
    if(node->is_node_category(AST::NodeType::Declaration)) {
        const auto &decl = AST::cast_to<AST::Declaration>(node);
        Type type{0, false};
        const bool unpacked = decl->get_unpacked_dims() && !decl->get_unpacked_dims()->empty();
        // Under a part of a module, a name declared in an inner block may
        // also be read outside that block, where it binds to a declaration
        // that is not under the node: it has no type.
        const bool inner = !m_whole && depth > 1;
        if(!inner &&
           (node->is_node_category(AST::NodeType::Var) ||
            node->is_node_category(AST::NodeType::Net)) &&
           !unpacked && decl->get_type() &&
           UnbasedUnsized::type_width(decl->get_type(), type.width, type.is_signed) &&
           type.width != 0) {
            record(decl->get_name(), type);
        } else {
            exclude(decl->get_name());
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
            // Under a part of a module the name may also be read outside the
            // loop: without a type, the loop variable is taken as an integer
            // all the same.
            const std::string &name = AST::cast_to<AST::Identifier>(var)->get_name();
            if(m_whole) {
                record(name, Type{32, true});
            } else {
                exclude(name);
            }
        }
    } else if(node->is_node_type(AST::NodeType::Function)) {
        // A function names its return variable, of another type.
        exclude(AST::cast_to<AST::Function>(node)->get_name());
    } else if(node->is_node_type(AST::NodeType::Task)) {
        exclude(AST::cast_to<AST::Task>(node)->get_name());
    }
    const unsigned inner = node->is_node_type(AST::NodeType::Block) ? depth + 1 : depth;
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        collect(child, inner);
    }
}

void DeclaredTypes::set(const std::string &name, const Type &type)
{
    m_ambiguous.erase(name);
    m_types[name] = type;
}

const DeclaredTypes::Type *DeclaredTypes::find(const std::string &name) const
{
    const auto known = m_types.find(name);
    return known == m_types.end() ? nullptr : &known->second;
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
