// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/fsm_alpha_rename.hpp>
#include <veriparse/passes/transformations/subroutine_port_normalizer.hpp>
#include "implicit_fsm_detail.hpp"
#include <veriparse/passes/transformations/scope_table.hpp>
#include <functional>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

using namespace FsmDetail;

namespace
{

/// Apply @p visit to the type and the dimensions of a declaration: its
/// children but the value it is given. They are read before the name is
/// declared (IEEE 1800-2017 §6.21).
int for_each_type_part(const AST::Node::Ptr &decl, const AST::Node::Ptr &value,
                       const std::function<int(const AST::Node::Ptr &)> &visit)
{
    const auto &children = decl->get_children();
    if(children) {
        for(const auto &child : *children) {
            if(child && child != value && visit(child)) {
                return 1;
            }
        }
    }
    return 0;
}

/// The names a statement reads or writes without declaring them, given
/// the ones @p bound around it.
void collect_free_names(const AST::Node::Ptr &node, const std::set<std::string> &bound,
                        std::set<std::string> &names);

/// The same over the statements of one scope: a declaration binds from
/// where it stands to the end of the scope.
void collect_free_names(const AST::Node::ListPtr &stmts, std::set<std::string> bound,
                        std::set<std::string> &names)
{
    if(!stmts) {
        return;
    }
    for(const auto &stmt : *stmts) {
        if(!stmt || !stmt->is_node_type(AST::NodeType::Var)) {
            collect_free_names(stmt, bound, names);
            continue;
        }
        const auto &var = AST::cast_to<AST::Var>(stmt);
        const AST::Node::Ptr init = AST::to_node(var->get_init());
        for_each_type_part(stmt, init, [&](const AST::Node::Ptr &part) {
            collect_free_names(part, bound, names);
            return 0;
        });
        bound.insert(var->get_name());
        collect_free_names(init, bound, names);
    }
}

void collect_free_names(const AST::Node::Ptr &node, const std::set<std::string> &bound,
                        std::set<std::string> &names)
{
    if(!node) {
        return;
    }
    if(node->get_node_type() == AST::NodeType::Identifier) {
        const auto &id = AST::cast_to<AST::Identifier>(node);
        if(!id->get_hier() && !bound.count(id->get_name())) {
            names.insert(id->get_name());
        }
        // The path of a hierarchical name holds index expressions, which
        // are read here.
    }
    if(node->is_node_type(AST::NodeType::Block)) {
        collect_free_names(AST::cast_to<AST::Block>(node)->get_statements(), bound, names);
        return;
    }
    const auto &children = node->get_children();
    if(children) {
        for(const auto &child : *children) {
            collect_free_names(child, bound, names);
        }
    }
}

/// The names a task takes from the scope that declares it: the ones its
/// body and the types of its formals do not declare, and every name of a
/// default argument value (IEEE 1800-2017 §13.5.3).
std::set<std::string> outer_names_of(const AST::Task::Ptr &task)
{
    std::set<std::string> names, formals;
    if(task->get_args()) {
        for(const auto &formal : *task->get_args()) {
            const AST::Node::Ptr value = formal->get_default_value();
            for_each_type_part(AST::to_node(formal), value, [&](const AST::Node::Ptr &part) {
                collect_free_names(part, formals, names);
                return 0;
            });
            formals.insert(formal->get_name());
            collect_free_names(value, {}, names);
        }
    }
    collect_free_names(task->get_statements(), formals, names);
    return names;
}

} // namespace

int FsmAlphaRename::process(AST::Node::Ptr node, AST::Node::Ptr parent)
{
    if(!node) {
        return 0;
    }
    if(!node->is_node_type(AST::NodeType::Module)) {
        return recurse_in_childs(node);
    }
    return rename_module(AST::cast_to<AST::Module>(node));
}

int FsmAlphaRename::rename_module(const AST::Module::Ptr &module)
{
    std::vector<AST::Initial::Ptr> initials;
    for(const auto &pair : collect_marked(module)) {
        if(pair.second->is_node_type(AST::NodeType::Initial)) {
            initials.push_back(AST::cast_to<AST::Initial>(pair.second));
        }
    }
    if(initials.empty()) {
        return 0;
    }

    // The formals of a task are read from its argument list.
    if(SubroutinePortNormalizer().run(AST::to_node(module))) {
        return 1;
    }

    m_declared.clear();
    m_used.clear();
    if(Analysis::UniqueDeclaration::analyze(AST::to_node(module), m_declared)) {
        LOG_ERROR_N(module) << "failed to analyze declarations";
        return 1;
    }
    // The module's own scope, shallow: what a process-level temporary can
    // shadow. The deep set above serves freshness only — it holds the
    // block locals themselves, which must not conflict with themselves.
    m_module_names.clear();
    {
        const auto &ports = module->get_ports();
        if(ports) {
            for(const auto &port : *ports) {
                if(port->is_node_type(AST::NodeType::Port)) {
                    m_module_names.insert(AST::cast_to<AST::Port>(port)->get_name());
                }
            }
        }
        const auto &items = module->get_items();
        if(items) {
            for(const auto &item : *items) {
                ScopeTable::for_each_bound_name(
                    item, [this](const std::string &name) { m_module_names.insert(name); });
            }
        }
    }

    // The tasks the marked processes reach, transitively: their locals
    // take part in the same substitutions once inlined.
    std::map<std::string, AST::Task::Ptr> tasks;
    {
        const auto &task_nodes = Analysis::Module::get_task_nodes(AST::to_node(module));
        if(task_nodes) {
            for(const auto &task : *task_nodes) {
                tasks[task->get_name()] = task;
            }
        }
    }
    const auto reached_from = [&tasks](const std::vector<AST::Node::Ptr> &roots) {
        std::set<std::string> reached;
        std::vector<std::string> worklist;
        for(const auto &root : roots) {
            std::set<std::string> called;
            collect_call_names(root, called);
            worklist.insert(worklist.end(), called.begin(), called.end());
        }
        while(!worklist.empty()) {
            const std::string name = worklist.back();
            worklist.pop_back();
            if(!tasks.count(name) || !reached.insert(name).second) {
                continue;
            }
            std::set<std::string> called;
            collect_call_names(AST::to_node(tasks.at(name)), called);
            worklist.insert(worklist.end(), called.begin(), called.end());
        }
        return reached;
    };
    const std::set<std::string> reached =
        reached_from(std::vector<AST::Node::Ptr>(initials.begin(), initials.end()));

    // Read before any renaming: a task is inlined inside the ones that call
    // it, where their formals and locals would capture the names it takes
    // from the module.
    std::map<std::string, std::set<std::string>> outer_names;
    for(const auto &name : reached) {
        outer_names[name] = outer_names_of(tasks.at(name));
        // A task is analyzed by its name alone: a fresh name must also be
        // clear of the ones used inside.
        const auto &children = tasks.at(name)->get_children();
        for(const auto &child : *children) {
            if(Analysis::UniqueDeclaration::analyze(child, m_declared)) {
                LOG_ERROR_N(tasks.at(name)) << "failed to analyze declarations";
                return 1;
            }
        }
    }
    for(const auto &name : reached) {
        m_callee_names.clear();
        for(const auto &callee : reached_from({AST::to_node(tasks.at(name))})) {
            const auto &names = outer_names.at(callee);
            m_callee_names.insert(names.begin(), names.end());
        }
        if(rename_task(tasks.at(name))) {
            return 1;
        }
    }

    for(const auto &initial : initials) {
        m_module_wide = true;
        m_seen.clear();
        std::vector<Frame> frames;
        if(rename_refs(initial->get_statement(), frames)) {
            return 1;
        }
    }
    return 0;
}

int FsmAlphaRename::rename_task(const AST::Task::Ptr &task)
{
    // The formals are the task's outermost bindings; the locals uniquify
    // against them and each other. Against the module, the inliner's site
    // prefixes keep task storage clear: only a name a called task takes
    // from the module is given up, by a formal and a local alike.
    m_module_wide = false;
    m_seen.clear();
    std::vector<Frame> frames;
    frames.emplace_back();
    const auto &formals = task->get_args();
    if(formals) {
        for(const auto &formal : *formals) {
            const std::string name = formal->get_name();
            // The type may read the formals before this one; the default
            // value reads the module.
            if(for_each_type_part(
                   AST::to_node(formal), formal->get_default_value(),
                   [&](const AST::Node::Ptr &part) { return rename_refs(part, frames); })) {
                return 1;
            }
            if(m_callee_names.count(name)) {
                formal->set_name(fresh_name(name));
            }
            frames.back()[name] = formal->get_name();
            m_seen.insert(name);
            m_seen.insert(formal->get_name());
        }
    }
    // The formals and the statements are one scope.
    return rename_statements(task->get_statements(), frames);
}

bool FsmAlphaRename::bound_in_frames(const std::string &name,
                                     const std::vector<Frame> &frames) const
{
    for(const auto &frame : frames) {
        if(frame.count(name)) {
            return true;
        }
    }
    return false;
}

std::string FsmAlphaRename::fresh_name(const std::string &base)
{
    for(unsigned int ordinal = 0;; ++ordinal) {
        const std::string candidate = base + "_" + std::to_string(ordinal);
        if(!Analysis::UniqueDeclaration::identifier_declaration_exists(candidate, m_declared) &&
           !m_used.count(candidate)) {
            m_used.insert(candidate);
            return candidate;
        }
    }
}

int FsmAlphaRename::rename_list(const AST::Node::ListPtr &stmts, std::vector<Frame> &frames)
{
    frames.emplace_back();
    const int ret = rename_statements(stmts, frames);
    frames.pop_back();
    return ret;
}

int FsmAlphaRename::rename_statements(const AST::Node::ListPtr &stmts, std::vector<Frame> &frames)
{
    if(stmts) {
        for(const auto &stmt : *stmts) {
            if(!stmt) {
                continue;
            }
            if(stmt->is_node_type(AST::NodeType::Var)) {
                const auto &var = AST::cast_to<AST::Var>(stmt);
                const std::string name = var->get_name();
                const AST::Node::Ptr init = AST::to_node(var->get_init());
                if(for_each_type_part(stmt, init, [&](const AST::Node::Ptr &part) {
                       return rename_refs(part, frames);
                   })) {
                    return 1;
                }
                // Renaming is for the names of two scopes: the arguments and
                // the body of a task are one, which declares a name once
                // (IEEE 1800-2017 §3.13). In a block, a second declaration
                // may come from another scope: an unrolled loop and a
                // constant branch leave theirs in the block around them.
                const bool in_task_body = !m_module_wide && frames.size() == 1;
                if(in_task_body && frames.back().count(name)) {
                    LOG_ERROR_N(var) << "'" << name << "' is already declared in the body of "
                                     << "the task, as an argument or a local (a loop unrolled "
                                     << "there leaves its own locals in it) — rename it";
                    return 1;
                }
                const bool conflict =
                    m_seen.count(name) != 0 ||
                    (m_module_wide ? m_module_names : m_callee_names).count(name) != 0;
                m_seen.insert(name);
                if(conflict) {
                    const std::string renamed = fresh_name(name);
                    var->set_name(renamed);
                    frames.back()[name] = renamed;
                    m_seen.insert(renamed);
                } else {
                    frames.back()[name] = name;
                }
                // The initializer resolves in the declaration's own scope.
                if(rename_refs(init, frames)) {
                    return 1;
                }
                continue;
            }
            if(rename_refs(stmt, frames)) {
                return 1;
            }
        }
    }
    return 0;
}

int FsmAlphaRename::rename_refs(const AST::Node::Ptr &node, std::vector<Frame> &frames)
{
    if(!node) {
        return 0;
    }
    // Only the exact Identifier renames: a Call subtype's name is a
    // subroutine, never a block local; a hierarchical leaf names another
    // scope, but the index expressions of its path are read here.
    if(node->get_node_type() == AST::NodeType::Identifier) {
        const auto &id = AST::cast_to<AST::Identifier>(node);
        if(!id->get_hier()) {
            for(auto it = frames.rbegin(); it != frames.rend(); ++it) {
                const auto &found = it->find(id->get_name());
                if(found != it->end()) {
                    if(found->second != id->get_name()) {
                        id->set_name(found->second);
                    }
                    break;
                }
            }
        }
    }
    if(node->is_node_type(AST::NodeType::Block)) {
        return rename_list(AST::cast_to<AST::Block>(node)->get_statements(), frames);
    }
    const auto &children = node->get_children();
    if(!children) {
        return 0;
    }
    for(const auto &child : *children) {
        if(rename_refs(child, frames)) {
            return 1;
        }
    }
    return 0;
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
