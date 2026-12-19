// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/localparam_inliner.hpp>
#include <veriparse/passes/transformations/ast_replace.hpp>
#include <veriparse/passes/transformations/unbased_unsized.hpp>
#include <veriparse/passes/transformations/param_value.hpp>
#include <veriparse/passes/analysis/module.hpp>
#include <veriparse/logger/logger.hpp>

#include <algorithm>
#include <iterator>
#include <set>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

LocalparamInliner::LocalparamInliner() : m_localparamlist(nullptr) {}

int LocalparamInliner::process(AST::Node::Ptr node, AST::Node::Ptr parent)
{
    m_localparamlist = Analysis::Module::get_localparam_nodes(node);
    if(!m_localparamlist) {
        return 0;
    }
    m_functions.clear();
    Analysis::Module::get_function_dictionary(node, m_functions);
    m_real_names = ParamValue::real_names(node);

    // The parameters still declared are the kept ones.
    m_parameters.clear();
    const AST::Param::ListPtr parameters = Analysis::Module::get_parameter_nodes(node);
    if(parameters) {
        for(const AST::Param::Ptr &param : *parameters) {
            m_parameters.insert(param->get_name());
        }
    }

    int ret = resolve_localparamlist();
    if(ret != 0) {
        return ret;
    }

    ASTReplace::ReplaceMap rmap;
    for(AST::Param::Ptr &p : *m_localparamlist) {
        const auto &val = p->get_value();
        if(val) {
            const auto &var = AST::cast_to<AST::Rvalue>(val)->get_var();
            if(var && m_declared.count(p->get_name()) == 0) {
                rmap[p->get_name()] = var;
            }
        }
    }

    ASTReplace::replace_identifier(node, rmap, parent);
    m_inlined = rmap;

    for(const auto &elt : rmap) {
        remove_localparam(node, elt.first, parent);
    }

    return 0;
}

int LocalparamInliner::resolve_localparamlist()
{
    // Inline parameters rvalue in all others localparams. The
    // algorithm is in O(n^2). For each localparam, we replace
    // the localparam rvalue in all other localparams. An unbased unsized
    // literal value spreads only once the localparam's type, resolved by the
    // first round, has sized it.
    std::set<std::string> deferred;
    auto spread = [&](bool literals) {
        for(const auto &pa : *m_localparamlist) {
            auto val = pa->get_value();
            if(!val) {
                if(!literals) {
                    LOG_WARNING_N(pa) << "missing value for localparam " << pa->get_name();
                }
                continue;
            }
            auto var = AST::cast_to<AST::Rvalue>(val)->get_var();
            if(!literals && UnbasedUnsized::contains(var)) {
                deferred.insert(pa->get_name());
                continue;
            }
            if(literals && deferred.count(pa->get_name()) == 0) {
                continue;
            }
            // Every parameter this one reads is declared before it and has
            // been spread into it: its value can take the parameter's type.
            // One that cannot stays declared, and a name in the others.
            std::set<std::string> kept = m_parameters;
            kept.insert(m_declared.cbegin(), m_declared.cend());
            if(m_declared.count(pa->get_name()) != 0 ||
               ParamValue::convert(pa, kept, m_functions, m_real_names)) {
                m_declared.insert(pa->get_name());
                continue;
            }
            var = AST::cast_to<AST::Rvalue>(pa->get_value())->get_var();
            for(const auto &pb : *m_localparamlist) {
                if(pa->get_name() != pb->get_name()) {
                    ASTReplace::replace_identifier(pb, pa->get_name(), var);
                }
            }
        }
    };

    spread(false);
    for(const auto &p : *m_localparamlist) {
        if(UnbasedUnsized::size_param_value(p)) {
            return 1;
        }
    }
    spread(true);

    return 0;
}

int LocalparamInliner::remove_localparam(const AST::Node::Ptr &node, const std::string &name,
                                         const AST::Node::Ptr &parent)
{
    if(node) {
        switch(node->get_node_type()) {
        case AST::NodeType::Param: {
            const auto &param = AST::cast_to<AST::Param>(node);
            if((parent) && (param->get_is_local()) && (param->get_name() == name)) {
                parent->remove(node);
            }
        } break;

        case AST::NodeType::Function:
            break;
        case AST::NodeType::Task:
            break;

        default: {
            AST::Node::ListPtr children = node->get_children();
            for(AST::Node::Ptr &child : *children) {
                remove_localparam(child, name, node);
            }
        }
        }
    } else {
        LOG_ERROR << "Empty node, parent is " << parent;
        return 1;
    }

    return 0;
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
