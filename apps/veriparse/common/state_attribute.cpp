// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include "state_attribute.hpp"

#include <veriparse/logger/logger.hpp>
#include <veriparse/parser/verilog.hpp>
#include <veriparse/passes/analysis/module.hpp>

#include <sstream>

namespace
{

/// The attributes on the only item of the only module of @p source, or null
/// when there is more: the text closed the attribute and went on.
Veriparse::AST::Pragma::ListPtr only_attributes(const Veriparse::AST::Node::Ptr &source)
{
    using namespace Veriparse;

    Passes::Analysis::Module::ModulesMap modules;
    if(Passes::Analysis::Module::get_module_dictionary(source, modules) || modules.size() != 1) {
        return nullptr;
    }
    const auto &items = modules.begin()->second->get_items();
    if(!items || items->size() != 1 || !items->front()->is_node_type(AST::NodeType::Pragmalist)) {
        return nullptr;
    }
    return AST::cast_to<AST::Pragmalist>(items->front())->get_pragmas();
}

} // namespace

bool parse_state_attribute(const std::string &text, bool sv_mode,
                           Veriparse::AST::Pragma::ListPtr &attributes)
{
    using namespace Veriparse;

    attributes = nullptr;
    if(text.find_first_not_of(" \t") == std::string::npos) {
        return true;
    }

    // The option is given as the file a syntax error is in. The line break
    // keeps a comment in the text from hiding what follows it.
    std::stringstream design;
    design << "`line 1 \"--fsm-state-attribute\" 0\nmodule state_attribute; (* " << text
           << "\n*) reg state; endmodule";
    Parser::Verilog verilog;
    verilog.set_sv_mode(sv_mode);
    if(verilog.parse(design) != 0) {
        return false;
    }

    const auto &read = only_attributes(verilog.get_source());
    if(!read) {
        LOG_ERROR << "--fsm-state-attribute: '" << text << "' is more than a list of attributes";
        return false;
    }
    for(const auto &attribute : *read) {
        const auto &value = attribute->get_expression();
        if(value && !value->is_node_category(AST::NodeType::Constant)) {
            LOG_ERROR << "--fsm-state-attribute: the value of '" << attribute->get_name()
                      << "' is not a literal (a string takes double quotes)";
            return false;
        }
    }
    attributes = read;
    return true;
}
