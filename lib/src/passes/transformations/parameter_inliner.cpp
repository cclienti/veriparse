// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/parameter_inliner.hpp>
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

ParameterInliner::ParameterInliner() : m_paramlist(nullptr), m_paramlist_inst(nullptr) {}

ParameterInliner::ParameterInliner(AST::ParamArg::ListPtr paramlist_inst)
    : m_paramlist(nullptr), m_paramlist_inst(paramlist_inst)
{
}

int ParameterInliner::process(AST::Node::Ptr node, AST::Node::Ptr parent)
{
    m_paramlist = Analysis::Module::get_parameter_nodes(node);
    m_functions.clear();
    Analysis::Module::get_function_dictionary(node, m_functions);
    m_real_names = ParamValue::real_names(node);
    if(!m_paramlist) {
        return 0;
    }

    int ret = resolve_paramlist();
    if(ret != 0) {
        return ret;
    }

    ASTReplace::ReplaceMap rmap;
    for(const auto &p : *m_paramlist) {
        AST::Node::Ptr val = p->get_value();
        if(val) {
            const auto &var = AST::cast_to<AST::Rvalue>(val)->get_var();
            const bool keep_param = is_kept(p->get_name()) || m_declared.count(p->get_name()) != 0;

            if(var && !keep_param) {
                rmap[p->get_name()] = var;
            }
        }
    }

    ASTReplace::replace_identifier(node, rmap, parent);
    m_inlined = rmap;

    // We does not know what parameter match in the
    // replace_identifier. This is not completely safe to
    // remove parameters. But if it fails, the code is not
    // syntactically correct.
    for(const auto &elt : rmap) {
        remove_parameter(node, elt.first, parent);
    }

    return declare_local(node);
}

bool ParameterInliner::is_kept(const std::string &name) const
{
    if(!m_paramlist_inst) {
        return false;
    }
    return std::any_of(m_paramlist_inst->cbegin(), m_paramlist_inst->cend(),
                       [&name](const AST::ParamArg::Ptr &pinst) {
                           return pinst->get_name() == name && !pinst->get_value();
                       });
}

std::set<std::string> ParameterInliner::kept_names() const
{
    std::set<std::string> names = m_declared;
    for(const AST::Param::Ptr &param : *m_paramlist) {
        if(is_kept(param->get_name())) {
            names.insert(param->get_name());
        }
    }
    return names;
}

int ParameterInliner::declare_local(const AST::Node::Ptr &node)
{
    if(m_declared.empty() || !node) {
        return 0;
    }
    if(!node->is_node_type(AST::NodeType::Module)) {
        if(node->is_node_type(AST::NodeType::Source) ||
           node->is_node_type(AST::NodeType::Description)) {
            const AST::Node::ListPtr children = node->get_children();
            for(const AST::Node::Ptr &child : *children) {
                declare_local(child);
            }
        }
        return 0;
    }

    // The parameter has its value: it is a localparam from here on.
    for(const AST::Param::Ptr &param : *m_paramlist) {
        if(m_declared.count(param->get_name()) != 0) {
            param->set_is_local(true);
        }
    }

    // One of the parameter port list goes first among the items: the list
    // holds no localparam in Verilog-1364.
    const auto &module = AST::cast_to<AST::Module>(node);
    const AST::Declaration::ListPtr header = module->get_params();
    if(!header) {
        return 0;
    }
    AST::Node::ListPtr items = module->get_items();
    if(!items) {
        items = std::make_shared<AST::Node::List>();
        module->set_items(items);
    }
    auto at = items->begin();
    for(auto it = header->begin(); it != header->end();) {
        if((*it)->is_node_type(AST::NodeType::Param) && m_declared.count((*it)->get_name()) != 0) {
            at = std::next(items->insert(at, *it));
            it = header->erase(it);
        } else {
            ++it;
        }
    }
    if(header->empty()) {
        module->set_params(nullptr);
    }
    return 0;
}

int ParameterInliner::resolve_paramlist()
{
    // if m_paramlist_inst is not null, we replace
    // corresponding values in paramlist by those given in
    // m_paramlist_inst
    if(m_paramlist_inst) {
        for(const auto &pinst : *m_paramlist_inst) {
            auto result = std::find_if(
                std::begin(*m_paramlist), std::end(*m_paramlist),
                [&](AST::Param::Ptr const &p) { return p->get_name() == pinst->get_name(); });

            if(result != std::end(*m_paramlist)) {
                const auto &p = *result;
                const auto &value = pinst->get_value();
                if(!value) {
                    continue;
                } else if(value->is_node_category(AST::NodeType::DataType) ||
                          value->is_node_type(AST::NodeType::Typedef)) {
                    // A type actual bound to a value formal (§23.10): the
                    // TypeParam of the same name would have consumed it. An
                    // array-typedef actual travels as a Typedef value.
                    LOG_ERROR_N(p) << "override of parameter '" << p->get_name() << "' with a type";
                    return 1;
                } else {
                    auto rvalue = value;
                    if(!value->is_node_type(AST::NodeType::Rvalue)) {
                        rvalue = std::make_shared<AST::Rvalue>(value, value->get_filename(),
                                                               value->get_line());
                    }
                    p->set_value(rvalue);
                }
            }
        }
    }

    // Inline parameters rvalue in all others parameters. The algorithm is
    // in O(n^2). For each parameter, we replace the parameter rvalue
    // in all other parameters. An unbased unsized literal value spreads only
    // once the parameter's type, resolved by the first round, has sized it.
    std::set<std::string> deferred;
    auto spread = [&](bool literals) {
        for(AST::Param::Ptr &pa : *m_paramlist) {
            auto val = pa->get_value();
            if(!val) {
                if(!literals) {
                    LOG_WARNING_N(pa) << "missing value for parameter " << pa->get_name();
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
            // A parameter that is kept stays a name in the others: its
            // value is whatever the module is later instantiated with.
            if(is_kept(pa->get_name())) {
                continue;
            }
            // Every parameter this one reads is declared before it and has
            // been spread into it: its value can take the parameter's type.
            // One that cannot stays declared, and a name in the others.
            if(m_declared.count(pa->get_name()) != 0 ||
               ParamValue::convert(pa, kept_names(), m_functions, m_real_names)) {
                m_declared.insert(pa->get_name());
                continue;
            }
            var = AST::cast_to<AST::Rvalue>(pa->get_value())->get_var();
            for(AST::Param::Ptr &pb : *m_paramlist) {
                if(pa->get_name() != pb->get_name()) {
                    ASTReplace::replace_identifier(pb, pa->get_name(), var);
                }
            }
        }
    };

    spread(false);
    for(const AST::Param::Ptr &p : *m_paramlist) {
        if(UnbasedUnsized::size_param_value(p)) {
            return 1;
        }
    }
    spread(true);

    return 0;
}

int ParameterInliner::remove_parameter(AST::Node::Ptr node, std::string name, AST::Node::Ptr parent)
{
    if(node) {
        switch(node->get_node_type()) {
        case AST::NodeType::Param: {
            const auto &param = AST::cast_to<AST::Param>(node);
            if((parent) && (!param->get_is_local()) && (param->get_name() == name)) {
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
                remove_parameter(child, name, node);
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
