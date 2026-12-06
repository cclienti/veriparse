// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/constant_select_naming.hpp>
#include <veriparse/passes/analysis/unique_declaration.hpp>
#include <veriparse/generators/verilog_generator.hpp>
#include <veriparse/logger/logger.hpp>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{
namespace
{
// A literal, or a concatenation or replication of them.
bool is_constant(const AST::Node::Ptr &node)
{
    if(!node) {
        return false;
    }
    if(node->is_node_category(AST::NodeType::Constant)) {
        return true;
    }
    if(!node->is_node_category(AST::NodeType::Concat) &&
       !node->is_node_type(AST::NodeType::Repeat)) {
        return false;
    }
    const AST::Node::ListPtr children = node->get_children();
    if(children->empty()) {
        return false;
    }
    for(const AST::Node::Ptr &child : *children) {
        if(!is_constant(child)) {
            return false;
        }
    }
    return true;
}

std::string text_of(const AST::Node::Ptr &node)
{
    return Generators::VerilogGenerator().render(node);
}
} // namespace

ConstantSelectNaming::ConstantSelectNaming(const Names &names) : m_names(names) {}

void ConstantSelectNaming::record(const std::map<std::string, AST::Node::Ptr> &inlined,
                                  Names &names)
{
    for(const auto &entry : inlined) {
        if(is_constant(entry.second)) {
            names.emplace(text_of(entry.second), entry.first);
        }
    }
}

int ConstantSelectNaming::process(AST::Node::Ptr node, AST::Node::Ptr parent)
{
    (void)parent;
    if(!node || !node->is_node_type(AST::NodeType::Module)) {
        return 0;
    }
    const auto &module = AST::cast_to<AST::Module>(node);

    m_declared.clear();
    m_identifiers.clear();
    m_localparams = std::make_shared<AST::Node::List>();
    if(Analysis::UniqueDeclaration::analyze(node, m_identifiers)) {
        return 1;
    }

    name_operands(node);
    if(m_localparams->empty()) {
        return 0;
    }

    AST::Node::ListPtr items = module->get_items();
    if(!items) {
        items = std::make_shared<AST::Node::List>();
        module->set_items(items);
    }
    items->insert(items->begin(), m_localparams->begin(), m_localparams->end());
    return 0;
}

void ConstantSelectNaming::name_operands(const AST::Node::Ptr &node)
{
    if(!node) {
        return;
    }
    if(node->is_node_category(AST::NodeType::Indirect)) {
        const auto &select = AST::cast_to<AST::Indirect>(node);
        if(is_constant(select->get_var())) {
            select->set_var(declare(select->get_var()));
        }
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        name_operands(child);
    }
}

AST::Node::Ptr ConstantSelectNaming::declare(const AST::Node::Ptr &constant)
{
    const std::string text = text_of(constant);
    auto declared = m_declared.find(text);
    if(declared == m_declared.end()) {
        // The name of the parameter the constant is the value of, when the
        // module has not given it to something else since.
        std::string name;
        const auto known = m_names.find(text);
        if(known != m_names.end() && m_identifiers.count(known->second) == 0) {
            name = known->second;
            m_identifiers.insert(name);
        } else {
            name = Analysis::UniqueDeclaration::get_unique_identifier("select_constant",
                                                                      m_identifiers);
        }

        // No type: the localparam has the width and the sign of its value
        // (IEEE 1800-2017 §6.20.2, IEEE 1364-2005 §4.10.1).
        const auto type =
            std::make_shared<AST::ImplicitType>(nullptr, AST::DataType::SigningEnum::NONE,
                                                constant->get_filename(), constant->get_line());
        const auto value =
            std::make_shared<AST::Rvalue>(constant, constant->get_filename(), constant->get_line());
        m_localparams->push_back(std::make_shared<AST::Param>(
            value, type, nullptr, true, name, constant->get_filename(), constant->get_line()));
        declared = m_declared.emplace(text, name).first;
    }
    return std::make_shared<AST::Identifier>(nullptr, nullptr, declared->second,
                                             constant->get_filename(), constant->get_line());
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
