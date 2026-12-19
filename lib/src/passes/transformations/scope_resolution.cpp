// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/scope_resolution.hpp>
#include <veriparse/passes/transformations/path_rules.hpp>
#include <veriparse/passes/transformations/scope_table.hpp>
#include <veriparse/passes/analysis/module.hpp>
#include <veriparse/passes/analysis/unique_declaration.hpp>
#include <veriparse/logger/logger.hpp>

#include <algorithm>
#include <functional>
#include <memory>
#include <set>
#include <tuple>
#include <vector>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

namespace
{

struct Scope;

/// An arm of a generate conditional: the construct, and the arm in it.
using Arm = std::pair<const AST::Node *, const AST::Node *>;

/// Whether a type has members: not known for one declared elsewhere.
enum class Members
{
    unknown,
    yes,
    no
};

/// One declaration, with everything in the tree that spells its name.
struct Binding
{
    std::string name;
    Scope *scope = nullptr;
    /// Keeps its name: the module's own, a subroutine, an instance, a type.
    bool fixed = false;
    /// The index of a `for` header.
    bool index = false;
    /// A constant: what the key of an array pattern may name.
    bool constant = false;
    /// The direction declaration of an argument in the body of a subroutine,
    /// which a second declaration may complete (`input a; reg a;`).
    bool completable = false;
    /// A type: whether it has members.
    Members members = Members::unknown;
    std::vector<std::function<void(const std::string &)>> spellings;
};

struct Scope
{
    Scope *parent = nullptr;
    /// The name a hierarchical path uses for it, empty if none.
    std::string label;
    /// The scope that label is looked up in.
    Scope *label_scope = nullptr;
    /// Its declarations are visible from the start: the items of a module
    /// or of a generate block, which have no order.
    bool unordered = false;
    std::map<std::string, Binding *> names;
    std::multimap<std::string, Scope *> labels;
    /// What spells the label of a block of a process or a subroutine.
    std::vector<std::function<void(const std::string &)>> spellings;
    /// A later pass may put that block in another scope (the one around it is
    /// dissolved or copied), or it stays where it is. Neither for a block
    /// that names the states of a machine.
    bool moves = false;
    bool stays = false;
    /// The block of a generate construct.
    bool generated = false;
    /// The outermost block of a marked process: its label names states and
    /// is kept when it can be.
    bool states = false;
    /// The body of a subroutine, and for a function whether its return
    /// value has members: its name followed by another one reads a member.
    bool subroutine = false;
    Members returns_members = Members::no;
    /// The arms of generate conditionals around it.
    std::vector<Arm> arms;
};

/// The names given to the declarations, or to the blocks, of one path, each
/// with the scope it stands in.
using SamePath = std::multimap<std::string, const Scope *>;

class ScopeResolver
{
public:
    explicit ScopeResolver(const std::set<std::string> &added) : m_added(added) {}

    int run(const AST::Module::Ptr &module);

    ScopeResolution::Renamed take_renamed() { return std::move(m_renamed); }

private:
    struct Path
    {
        AST::Identifier::Ptr identifier;
        Scope *scope;
    };

    Scope *open(Scope *parent, const std::string &label, bool unordered);
    Binding *bind(Scope *scope, const std::string &name);
    static Binding *lookup(const Scope *scope, const std::string &name);
    /// Whether @p type, read in @p scope, has members.
    static Members members_of(const AST::DataType::Ptr &type, const Scope *scope);

    int declare(const AST::Node::Ptr &item, Scope *scope);
    int declare_name(const AST::Node::Ptr &item, const std::string &name, Scope *scope,
                     bool constant, std::function<void(const std::string &)> spelling);
    void declare_enumerators(const AST::DataType::Ptr &type, Scope *scope);
    int declare_all(const AST::Node::ListPtr &items, Scope *scope);

    int visit(const AST::Node::Ptr &node, Scope *scope);
    int visit_children(const AST::Node::Ptr &node, Scope *scope);
    int visit_arm(const AST::Node::Ptr &construct, const AST::Node::Ptr &arm, Scope *scope);
    int visit_items(const AST::Node::ListPtr &items, Scope *scope);
    int visit_declaration(const AST::Declaration::Ptr &decl, Scope *scope);
    int visit_subroutine(const AST::Node::Ptr &node, Scope *scope);
    int visit_for(const AST::ForStatement::Ptr &node, Scope *scope);
    void visit_identifier(const AST::Identifier::Ptr &id, Scope *scope);
    void collect_members(const AST::Node::Ptr &node);
    bool is_added(const AST::Node::Ptr &item) const;

    Scope *open_block(const AST::Node::Ptr &block, const std::string &label, Scope *scope,
                      std::function<void(const std::string &)> spelling);
    int bind_path(const Path &path);
    void bind_disable(const Path &path) const;
    /// What a path is, with what it names in the module.
    struct Judged
    {
        PathVerdict verdict = PathVerdict::not_of_the_module;
        /// The label or the declaration a refusal is about.
        std::string name;
        /// The blocks each label names, none for a label that names no block.
        std::vector<std::vector<Scope *>> blocks;
        /// The declaration a label names, and that label; for a path written
        /// inside the block it names, the local it reads.
        Binding *declaration = nullptr;
        std::size_t declared_at = 0;
        /// The declaration the name after the labels reads.
        Binding *leaf = nullptr;
    };
    Judged judge_path(const Path &path) const;
    bool names_hidden(const std::vector<Scope *> &from, const std::string &label) const;
    void record_hidden();
    void assign_module_labels(const std::set<std::string> &fixed);
    bool label_is_free(const std::string &label, const Scope *scope) const;
    static void rename_block(const Scope *scope, const std::string &label);
    std::set<std::string> assign_labels(const std::set<std::string> &fixed);
    int check_undeclared() const;
    void assign_names();
    void record_block(const Scope *scope, const std::string &label);

    /// The subroutines whose names give way to those of the module.
    const std::set<std::string> &m_added;
    std::string m_module_name;
    std::vector<std::unique_ptr<Scope>> m_scopes;
    std::vector<std::unique_ptr<Binding>> m_bindings;
    std::vector<Path> m_paths;
    std::vector<Path> m_disables;
    /// The names read that nothing in scope declares. One read by the code of
    /// a process or a subroutine alone is no implicit net (IEEE 1800-2017
    /// §6.10): the statement that reads it first is kept.
    std::set<std::string> m_free;
    std::map<std::string, AST::Node::Ptr> m_undeclared;
    std::set<std::string> m_implicit;
    std::set<std::string> m_members;
    /// Every name of the module, for freshness.
    Analysis::UniqueDeclaration::IdentifierSet m_used;
    bool m_procedural = false;
    std::vector<Arm> m_arms;
    /// The number of loops around the node visited.
    unsigned int m_loops = 0;
    /// Inside a marked process, or a task one may call: a label there names
    /// the states of the machine (ADR-0014 §10.1).
    bool m_names_states = false;
    bool m_has_machine = false;
    /// The generate blocks and the outermost blocks of the processes, by the
    /// label they are given.
    std::map<std::string, std::vector<const Scope *>> m_label_users;
    ScopeResolution::Renamed m_renamed;
};

/// The labels a path goes through to reach @p scope, from the module.
std::string path_of(const Scope *scope)
{
    while(scope && scope->label.empty()) {
        scope = scope->parent;
    }
    return scope ? path_of(scope->label_scope) + scope->label + "." : std::string();
}

/// The same for a reader of another module: what is in an unnamed generate
/// block is at no path that can be written.
std::string recorded_path_of(const Scope *scope)
{
    for(const Scope *around = scope->label_scope; around && around->parent;
        around = around->label_scope ? around->label_scope : around->parent) {
        if(around->unordered && around->label.empty()) {
            return std::string();
        }
    }
    return path_of(scope);
}

/// Whether @p scope is declared in a generate block without a name: nothing
/// outside that block names it (IEEE 1800-2017 §27.6).
bool is_hidden(const Scope *scope)
{
    const Scope *around = scope->label_scope;
    return around && around->parent && around->unordered && around->label.empty();
}

/// Whether the scope a path looks the label of @p scope up in declares that
/// name: the path then reads the declaration (a member of a structure, an
/// instance), not the block.
bool is_shadowed(const Scope *scope)
{
    const Scope *around = scope->label_scope;
    while(around && around->parent && around->label.empty()) {
        around = around->parent;
    }
    // A subroutine is itself the declaration of its name.
    return !scope->subroutine && around && around->names.count(scope->label) != 0;
}

/// The innermost generate block around @p scope, or the module.
const Scope *generate_block_of(const Scope *scope)
{
    while(!scope->unordered) {
        scope = scope->parent;
    }
    return scope;
}

Scope *ScopeResolver::open(Scope *parent, const std::string &label, bool unordered)
{
    m_scopes.push_back(std::make_unique<Scope>());
    Scope *scope = m_scopes.back().get();
    scope->parent = parent;
    scope->label = label;
    scope->unordered = unordered;
    scope->arms = m_arms;
    if(!label.empty()) {
        // A block without a name adds no label to a path, but nothing outside
        // an unnamed generate block names what is in it (§27.6).
        for(Scope *around = parent; around; around = around->parent) {
            around->labels.emplace(label, scope);
            scope->label_scope = around;
            if(!around->label.empty() || around->unordered) {
                break;
            }
        }
    }
    return scope;
}

Binding *ScopeResolver::bind(Scope *scope, const std::string &name)
{
    m_bindings.push_back(std::make_unique<Binding>());
    Binding *binding = m_bindings.back().get();
    binding->name = name;
    binding->scope = scope;
    scope->names[name] = binding;
    return binding;
}

Members ScopeResolver::members_of(const AST::DataType::Ptr &type, const Scope *scope)
{
    if(!type) {
        return Members::no;
    }
    if(type->is_node_type(AST::NodeType::StructType) ||
       type->is_node_type(AST::NodeType::UnionType)) {
        return Members::yes;
    }
    if(type->is_node_type(AST::NodeType::NamedType)) {
        const auto &named = AST::cast_to<AST::NamedType>(type);
        const bool local = !named->get_scope() || named->get_scope()->empty();
        const Binding *binding = local ? lookup(scope, named->get_name()) : nullptr;
        return binding ? binding->members : Members::unknown;
    }
    return type->is_node_type(AST::NodeType::TypeOpType) ? Members::unknown : Members::no;
}

Binding *ScopeResolver::lookup(const Scope *scope, const std::string &name)
{
    for(; scope; scope = scope->parent) {
        const auto found = scope->names.find(name);
        if(found != scope->names.end()) {
            return found->second;
        }
    }
    return nullptr;
}

int ScopeResolver::declare_name(const AST::Node::Ptr &item, const std::string &name, Scope *scope,
                                bool constant, std::function<void(const std::string &)> spelling)
{
    const auto found = scope->names.find(name);
    Binding *binding = found == scope->names.end() ? nullptr : found->second;
    const bool is_port = item->is_node_type(AST::NodeType::Port);
    if(binding && !scope->unordered && !binding->completable && !is_port) {
        LOG_ERROR_N(item) << "'" << name << "' is declared twice in the same scope (IEEE "
                          << "1800-2017 §23.9)";
        return 1;
    }
    if(!binding) {
        binding = bind(scope, name);
        binding->fixed = scope->parent == nullptr;
    }
    binding->constant = constant;
    binding->completable = is_port;
    binding->spellings.push_back(std::move(spelling));
    return 0;
}

void ScopeResolver::declare_enumerators(const AST::DataType::Ptr &type, Scope *scope)
{
    ScopeTable::for_each_enumerator(type, [&](const std::string &name, const AST::Node::Ptr &node) {
        // `enum {A} x, y;` carries the enumeration once per variable.
        const auto found = scope->names.find(name);
        Binding *binding = found == scope->names.end() ? bind(scope, name) : found->second;
        binding->constant = true;
        const auto &item = AST::cast_to<AST::EnumItem>(node);
        // The names that a ranged enumerator stands for are made from its own.
        binding->fixed = binding->fixed || scope->parent == nullptr || item->get_range();
        if(!item->get_range()) {
            binding->spellings.push_back(
                [item](const std::string &renamed) { item->set_name(renamed); });
        }
    });
}

int ScopeResolver::declare(const AST::Node::Ptr &item, Scope *scope)
{
    switch(item->get_node_type()) {
    case AST::NodeType::Genvar: {
        const auto &genvar = AST::cast_to<AST::Genvar>(item);
        return declare_name(item, genvar->get_name(), scope, true,
                            [genvar](const std::string &name) { genvar->set_name(name); });
    }
    case AST::NodeType::Port: {
        const auto &port = AST::cast_to<AST::Port>(item);
        const std::string name = !port->get_name().empty() || !port->get_decl()
                                     ? port->get_name()
                                     : port->get_decl()->get_name();
        return declare_name(item, name, scope, false, [port](const std::string &renamed) {
            if(!port->get_name().empty()) {
                port->set_name(renamed);
            }
            if(port->get_decl()) {
                port->get_decl()->set_name(renamed);
            }
        });
    }
    case AST::NodeType::Typedef:
    case AST::NodeType::TypeParam:
    case AST::NodeType::NetTypeDecl: {
        const auto &decl = AST::cast_to<AST::Declaration>(item);
        const Members members = item->is_node_type(AST::NodeType::Typedef)
                                    ? members_of(decl->get_type(), scope)
                                    : Members::unknown;
        Binding *binding = bind(scope, decl->get_name());
        binding->fixed = true;
        binding->members = members;
        declare_enumerators(decl->get_type(), scope);
        return 0;
    }
    case AST::NodeType::Function:
    case AST::NodeType::Task:
        ScopeTable::for_each_bound_name(
            item, [&](const std::string &name) { bind(scope, name)->fixed = true; });
        return 0;
    case AST::NodeType::Instancelist: {
        const auto &instances = AST::cast_to<AST::Instancelist>(item)->get_instances();
        if(instances) {
            for(const auto &instance : *instances) {
                if(!instance->get_name().empty()) {
                    bind(scope, instance->get_name())->fixed = true;
                }
            }
        }
        return 0;
    }
    default:
        break;
    }
    if(item->is_node_type(AST::NodeType::Var) || item->is_node_category(AST::NodeType::Net) ||
       item->is_node_type(AST::NodeType::Param) || item->is_node_type(AST::NodeType::Arg)) {
        const auto &decl = AST::cast_to<AST::Declaration>(item);
        declare_enumerators(decl->get_type(), scope);
        return declare_name(item, decl->get_name(), scope, item->is_node_type(AST::NodeType::Param),
                            [decl](const std::string &name) { decl->set_name(name); });
    }
    return 0;
}

/// The declarations among the items of an unordered scope, through the
/// attributes and the generate regions, which are no scopes.
int ScopeResolver::declare_all(const AST::Node::ListPtr &items, Scope *scope)
{
    if(!items) {
        return 0;
    }
    for(const auto &item : *items) {
        if(!item) {
            continue;
        }
        int ret = 0;
        if(item->is_node_type(AST::NodeType::Pragmalist)) {
            ret = declare_all(AST::cast_to<AST::Pragmalist>(item)->get_statements(), scope);
        } else if(item->is_node_type(AST::NodeType::GenerateStatement)) {
            ret = declare_all(AST::cast_to<AST::GenerateStatement>(item)->get_items(), scope);
        } else {
            ret = declare(item, scope);
        }
        if(ret) {
            return 1;
        }
    }
    return 0;
}

int ScopeResolver::visit_children(const AST::Node::Ptr &node, Scope *scope)
{
    const AST::Node::ListPtr children = node->get_children();
    for(const auto &child : *children) {
        if(visit(child, scope)) {
            return 1;
        }
    }
    return 0;
}

int ScopeResolver::visit_items(const AST::Node::ListPtr &items, Scope *scope)
{
    if(!items) {
        return 0;
    }
    for(const auto &item : *items) {
        if(visit(item, scope)) {
            return 1;
        }
    }
    return 0;
}

/// The type is read before the name is declared, the initial value after.
int ScopeResolver::visit_declaration(const AST::Declaration::Ptr &decl, Scope *scope)
{
    const AST::Node::Ptr node = AST::to_node(decl);
    std::set<AST::Node::Ptr> type_parts;
    if(decl->get_type()) {
        type_parts.insert(AST::to_node(decl->get_type()));
    }
    if(decl->get_unpacked_dims()) {
        for(const auto &dim : *decl->get_unpacked_dims()) {
            type_parts.insert(AST::to_node(dim));
        }
    }
    for(const auto &part : type_parts) {
        if(visit(part, scope)) {
            return 1;
        }
    }
    // A member of a structure is declared in the structure.
    if(!scope->unordered && !node->is_node_type(AST::NodeType::Member) && declare(node, scope)) {
        return 1;
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const auto &child : *children) {
        if(child && !type_parts.count(child) && visit(child, scope)) {
            return 1;
        }
    }
    return 0;
}

int ScopeResolver::visit_subroutine(const AST::Node::Ptr &node, Scope *scope)
{
    const bool is_function = node->is_node_type(AST::NodeType::Function);
    AST::Arg::ListPtr args;
    AST::Node::ListPtr statements;
    std::string name;
    if(is_function) {
        const auto &function = AST::cast_to<AST::Function>(node);
        std::tie(name, args, statements) =
            std::make_tuple(function->get_name(), function->get_args(), function->get_statements());
        if(visit(AST::to_node(function->get_return_type()), scope)) {
            return 1;
        }
    } else {
        const auto &task = AST::cast_to<AST::Task>(node);
        std::tie(name, args, statements) =
            std::make_tuple(task->get_name(), task->get_args(), task->get_statements());
    }

    Scope *body = open(scope, name, false);
    body->subroutine = true;
    if(is_function) {
        body->returns_members =
            members_of(AST::cast_to<AST::Function>(node)->get_return_type(), scope);
    }
    if(args) {
        for(const auto &arg : *args) {
            // A default value is read where the subroutine is declared
            // (IEEE 1800-2017 §13.5.3).
            const AST::Node::Ptr value = arg->get_default_value();
            const AST::Node::ListPtr children = arg->get_children();
            for(const auto &child : *children) {
                if(visit(child, child == value ? scope : body)) {
                    return 1;
                }
            }
            if(declare(AST::to_node(arg), body)) {
                return 1;
            }
        }
    }
    return visit_items(statements, body);
}

int ScopeResolver::visit_for(const AST::ForStatement::Ptr &node, Scope *scope)
{
    if(node->get_var_decl() != AST::ForStatement::Var_declEnum::NONE && node->get_pre() &&
       node->get_pre()->get_left()) {
        const AST::Node::Ptr var = node->get_pre()->get_left()->get_var();
        if(var && var->is_node_type(AST::NodeType::Identifier)) {
            scope = open(scope, "", false);
            Binding *index = bind(scope, AST::cast_to<AST::Identifier>(var)->get_name());
            index->index = true;
            index->constant = true;
        }
    }
    return visit_children(AST::to_node(node), scope);
}

void ScopeResolver::visit_identifier(const AST::Identifier::Ptr &id, Scope *scope)
{
    if(ScopeTable::is_module_scope(id->get_scope())) {
        id->set_scope(nullptr);
        scope = m_scopes.front().get();
    } else if(id->get_scope() && !id->get_scope()->empty()) {
        return; // a name of a package
    }
    if(id->get_hier()) {
        m_paths.push_back({id, scope});
        return;
    }
    Binding *binding = lookup(scope, id->get_name());
    if(!binding) {
        m_free.insert(id->get_name());
        if(m_procedural) {
            m_undeclared.emplace(id->get_name(), id);
        } else {
            m_implicit.insert(id->get_name());
        }
        return;
    }
    binding->spellings.push_back([id](const std::string &name) { id->set_name(name); });
}

int ScopeResolver::visit_arm(const AST::Node::Ptr &construct, const AST::Node::Ptr &arm,
                             Scope *scope)
{
    m_arms.emplace_back(construct.get(), arm.get());
    const int ret = visit(arm, scope);
    m_arms.pop_back();
    return ret;
}

int ScopeResolver::visit(const AST::Node::Ptr &node, Scope *scope)
{
    if(!node) {
        return 0;
    }
    switch(node->get_node_type()) {
    case AST::NodeType::Function:
    case AST::NodeType::Task: {
        if(!scope->unordered && declare(node, scope)) {
            return 1;
        }
        const bool saved = m_procedural;
        m_procedural = true;
        m_names_states = m_has_machine;
        const int ret = visit_subroutine(node, scope);
        m_procedural = saved;
        m_names_states = false;
        return ret;
    }
    case AST::NodeType::Initial:
    case AST::NodeType::Always:
    case AST::NodeType::AlwaysFF:
    case AST::NodeType::AlwaysComb:
    case AST::NodeType::AlwaysLatch: {
        m_procedural = true;
        const int ret = visit_children(node, scope);
        m_procedural = false;
        return ret;
    }
    case AST::NodeType::Block: {
        const auto &block = AST::cast_to<AST::Block>(node);
        Scope *inner = open_block(node, block->get_scope(), scope,
                                  [block](const std::string &name) { block->set_scope(name); });
        if(inner->unordered && declare_all(block->get_statements(), inner)) {
            return 1;
        }
        return visit_items(block->get_statements(), inner);
    }
    case AST::NodeType::ParallelBlock: {
        const auto &block = AST::cast_to<AST::ParallelBlock>(node);
        return visit_items(block->get_statements(), open_block(node, block->get_scope(), scope,
                                                               [block](const std::string &name) {
                                                                   block->set_scope(name);
                                                               }));
    }
    case AST::NodeType::ForStatement: {
        ++m_loops;
        const int ret = visit_for(AST::cast_to<AST::ForStatement>(node), scope);
        --m_loops;
        return ret;
    }
    case AST::NodeType::IfStatement:
        if(!m_procedural) {
            const auto &branch = AST::cast_to<AST::IfStatement>(node);
            return visit(branch->get_cond(), scope) ||
                           visit_arm(node, branch->get_true_statement(), scope) ||
                           visit_arm(node, branch->get_false_statement(), scope)
                       ? 1
                       : 0;
        }
        break;
    case AST::NodeType::RepeatStatement: {
        ++m_loops;
        const int ret = visit_children(node, scope);
        --m_loops;
        return ret;
    }
    case AST::NodeType::Genvar:
        return scope->unordered ? 0 : declare(node, scope);
    case AST::NodeType::Port: {
        // The direction of an argument, in the body of a subroutine.
        const auto &port = AST::cast_to<AST::Port>(node);
        if(port->get_decl()) {
            const AST::Node::ListPtr children = port->get_decl()->get_children();
            for(const auto &child : *children) {
                if(visit(child, scope)) {
                    return 1;
                }
            }
        }
        if(visit(port->get_expr(), scope)) {
            return 1;
        }
        return scope->unordered ? 0 : declare(node, scope);
    }
    case AST::NodeType::Disable: {
        // The name of a block or of a task.
        const AST::Node::Ptr dest = AST::cast_to<AST::Disable>(node)->get_dest();
        if(dest && dest->get_node_type() == AST::NodeType::Identifier) {
            m_disables.push_back({AST::cast_to<AST::Identifier>(dest), scope});
        }
        return 0;
    }
    case AST::NodeType::PatternItem: {
        const auto &item = AST::cast_to<AST::PatternItem>(node);
        const AST::Node::Ptr key = item->get_key();
        if(key && key->get_node_type() == AST::NodeType::Identifier) {
            // The key is the name of a member, or the constant index of an
            // array element (IEEE 1800-2017 §10.9).
            const auto &id = AST::cast_to<AST::Identifier>(key);
            const Binding *binding = lookup(scope, id->get_name());
            if(ScopeTable::is_module_scope(id->get_scope()) ||
               (binding && binding->constant && !m_members.count(id->get_name()))) {
                visit_identifier(id, scope);
            }
        } else if(visit(key, scope)) {
            return 1;
        }
        return visit(item->get_value(), scope);
    }
    case AST::NodeType::Identifier:
        visit_identifier(AST::cast_to<AST::Identifier>(node), scope);
        return visit_children(node, scope); // the indices of a path
    case AST::NodeType::NamedType: {
        // The name of a type never changes.
        const auto &named = AST::cast_to<AST::NamedType>(node);
        if(ScopeTable::is_module_scope(named->get_scope())) {
            named->set_scope(nullptr);
        }
        break;
    }
    default:
        break;
    }
    if(!m_procedural && node->is_node_category(AST::NodeType::CaseStatement)) {
        const auto &cases = AST::cast_to<AST::CaseStatement>(node);
        if(visit(cases->get_comp(), scope)) {
            return 1;
        }
        if(cases->get_caselist()) {
            for(const auto &item : *cases->get_caselist()) {
                if(visit_arm(node, AST::to_node(item), scope)) {
                    return 1;
                }
            }
        }
        return 0;
    }
    if(Analysis::Module::is_fsm_mark(node)) {
        m_names_states = true;
        const int ret = visit_children(node, scope);
        m_names_states = false;
        return ret;
    }
    if(node->is_node_category(AST::NodeType::Call)) {
        const auto &call = AST::cast_to<AST::Call>(node);
        if(ScopeTable::is_module_scope(call->get_scope())) {
            call->set_scope(nullptr);
        }
        if(call->get_hier()) {
            m_paths.push_back({call, scope});
        }
    } else if(node->is_node_category(AST::NodeType::Declaration)) {
        return visit_declaration(AST::cast_to<AST::Declaration>(node), scope);
    }
    return visit_children(node, scope);
}

/// IEEE 1800-2017 §23.6 and §23.8: the first label is searched from the
/// scope of the reference outwards, the others inside the one before.
/// The scopes named @p name in one of @p scopes: more than one for the
/// alternatives of a generate conditional (§27.5).
std::vector<Scope *> labelled(const std::vector<Scope *> &scopes, const std::string &name)
{
    std::vector<Scope *> found;
    for(const Scope *scope : scopes) {
        const auto range = scope->labels.equal_range(name);
        for(auto it = range.first; it != range.second; ++it) {
            found.push_back(it->second);
        }
    }
    return found;
}

void spelled_by(const std::vector<Scope *> &scopes,
                const std::function<void(const std::string &)> &spelling)
{
    for(Scope *scope : scopes) {
        scope->spellings.push_back(spelling);
    }
}

/// The block of a process, or the subroutine, that holds @p scope.
const Scope *outermost_block_of(const Scope *scope)
{
    while(scope->parent && !scope->parent->unordered) {
        scope = scope->parent;
    }
    return scope;
}

Scope *ScopeResolver::open_block(const AST::Node::Ptr &block, const std::string &label,
                                 Scope *scope, std::function<void(const std::string &)> spelling)
{
    Scope *inner = open(scope, label, !m_procedural && block->is_node_type(AST::NodeType::Block));
    if(m_procedural && !label.empty()) {
        inner->moves = !m_names_states && (m_loops != 0 || outermost_block_of(inner) != inner ||
                                           generate_block_of(scope) != m_scopes.front().get());
        inner->stays = !m_names_states && !inner->moves;
        inner->states = m_names_states && scope->unordered;
        inner->spellings.push_back(std::move(spelling));
    } else if(inner->unordered && !label.empty()) {
        inner->generated = true;
        inner->spellings.push_back(std::move(spelling));
    }
    return inner;
}

void ScopeResolver::bind_disable(const Path &path) const
{
    const AST::Identifier::Ptr id = path.identifier;
    const auto spelling = [id](const std::string &name) { id->set_name(name); };
    const auto labels = id->get_hier() ? id->get_hier()->get_labellist() : nullptr;
    const std::string first =
        labels && !labels->empty() ? labels->front()->get_name() : id->get_name();
    std::vector<Scope *> scopes;
    for(Scope *scope = path.scope; scope && scopes.empty(); scope = scope->parent) {
        scopes = labelled({scope}, first);
    }
    if(labels && !labels->empty()) {
        for(auto label = labels->begin();;) {
            const AST::HierLabel::Ptr spelled = *label;
            spelled_by(scopes, [spelled](const std::string &name) { spelled->set_name(name); });
            if(++label == labels->end()) {
                break;
            }
            scopes = labelled(scopes, (*label)->get_name());
        }
        scopes = labelled(scopes, id->get_name());
    }
    spelled_by(scopes, spelling);
}

/// A path goes through generate blocks and instances. Into the procedural
/// code it has one label only, the block of a process found from where the
/// path is written: this is what Vivado reads, where IEEE 1800-2017 §23.6
/// allows any path, also into a subroutine. The others are refused, and the
/// blocks they would need can then be dissolved.
/// Whether a label that nothing visible answers to names a block or a
/// subroutine declared in a generate block without a name, which the passes
/// that work by label would find. @p from holds the scopes the label is
/// looked up in, none for the first label of a path.
bool ScopeResolver::names_hidden(const std::vector<Scope *> &from, const std::string &label) const
{
    return std::any_of(m_scopes.begin(), m_scopes.end(), [&](const auto &scope) {
        if(scope->label != label || !is_hidden(scope.get())) {
            return false;
        }
        const Scope *around = scope->label_scope;
        while(around->parent && around->label.empty()) {
            around = around->parent;
        }
        return from.empty() || std::find(from.begin(), from.end(), around) != from.end();
    });
}

/// What @p path is, and what it names: nothing in the tree changes here.
ScopeResolver::Judged ScopeResolver::judge_path(const Path &path) const
{
    const auto &labels = path.identifier->get_hier()->get_labellist();
    Judged judged;
    judged.blocks.resize(labels->size());
    const auto refused = [&judged](PathVerdict verdict, const std::string &name) {
        judged.verdict = verdict;
        judged.name = name;
        return judged;
    };
    const auto accepted = [&judged](PathVerdict verdict) {
        judged.verdict = verdict;
        return judged;
    };

    auto label = labels->begin();
    std::size_t index = 0;
    std::vector<Scope *> scopes;
    bool process = false;
    for(Scope *scope = path.scope; scope; scope = scope->parent) {
        scopes = labelled({scope}, (*label)->get_name());
        if(!scopes.empty()) {
            judged.blocks[0] = scopes;
            // The scope of that label the path is written in, if any.
            const auto own =
                std::find_if(scopes.begin(), scopes.end(), [&path](const Scope *found) {
                    const Scope *around = path.scope;
                    while(around && around != found) {
                        around = around->parent;
                    }
                    return around == found;
                });
            // Inside a function its name is the return value: what follows
            // is a member of it when its type has members, whatever the
            // function declares by that name. A type declared elsewhere is
            // not known here: the name is taken for a member, and the
            // lowering of the structures refuses it if the type has none.
            if(own != scopes.end() && (*own)->returns_members != Members::no) {
                return accepted(PathVerdict::return_value);
            }
            // The block of a process is read by its label; a subroutine is
            // not.
            if(std::any_of(scopes.begin(), scopes.end(), [](const Scope *found) {
                   return !found->unordered && outermost_block_of(found)->subroutine;
               })) {
                return refused(PathVerdict::into_procedural_code, (*label)->get_name());
            }
            // Written inside the block it names, the path reads a local
            // that is visible there: the unique name it is given is enough,
            // and no later pass has a label to follow. What comes after the
            // local is a member of it.
            if(own != scopes.end() && !(*own)->unordered &&
               !path.identifier->is_node_category(AST::NodeType::Call)) {
                const std::string &next = labels->size() > 1
                                              ? (*std::next(labels->begin()))->get_name()
                                              : path.identifier->get_name();
                const auto local = (*own)->names.find(next);
                if(local != (*own)->names.end()) {
                    judged.declaration = local->second;
                    return accepted(PathVerdict::own_block);
                }
            }
            process = std::any_of(scopes.begin(), scopes.end(),
                                  [](const Scope *found) { return !found->unordered; });
            break;
        }
        const auto found = scope->names.find((*label)->get_name());
        if(found != scope->names.end()) {
            judged.declaration = found->second;
            judged.declared_at = 0;
            return accepted(PathVerdict::declaration);
        }
    }
    if(scopes.empty()) {
        if((*label)->get_name() != m_module_name) {
            return names_hidden({}, (*label)->get_name())
                       ? refused(PathVerdict::hidden_in_unnamed_generate, (*label)->get_name())
                       : accepted(PathVerdict::not_of_the_module);
        }
        scopes.push_back(m_scopes.front().get());
    }
    for(++label, ++index; label != labels->end(); ++label, ++index) {
        const std::string &name = (*label)->get_name();
        const std::vector<Scope *> next = labelled(scopes, name);
        if(!next.empty()) {
            // A label after the first that names a block of the procedural
            // code is one too many.
            if(std::any_of(next.begin(), next.end(),
                           [](const Scope *found) { return !found->unordered; })) {
                return refused(PathVerdict::into_procedural_code, name);
            }
            scopes = next;
            judged.blocks[index] = next;
            continue;
        }
        for(const Scope *scope : scopes) {
            const auto found = scope->names.find(name);
            if(found == scope->names.end()) {
                continue;
            }
            // A block of a process declares no instance: the name is a
            // variable, and what follows a member of it, which no later
            // pass reads through a path.
            if(!scope->unordered) {
                return refused(PathVerdict::member_of_a_process_local, name);
            }
            judged.declaration = found->second;
            judged.declared_at = index;
            return accepted(PathVerdict::declaration);
        }
        return names_hidden(scopes, name) ? refused(PathVerdict::hidden_in_unnamed_generate, name)
                                          : accepted(PathVerdict::not_of_the_module);
    }
    if(!path.identifier->is_node_category(AST::NodeType::Call)) { // a subroutine keeps its name
        for(const Scope *scope : scopes) {
            const auto found = scope->names.find(path.identifier->get_name());
            if(found != scope->names.end()) {
                judged.leaf = found->second;
                break;
            }
        }
    }
    return accepted(process ? PathVerdict::process_block : PathVerdict::generate_block);
}

/// Refuse @p path, or record what spells the names it goes through.
int ScopeResolver::bind_path(const Path &path)
{
    const auto &labels = path.identifier->get_hier()->get_labellist();
    if(!labels || labels->empty()) {
        return 0;
    }
    const Judged judged = judge_path(path);
    if(is_refused(judged.verdict)) {
        std::string written;
        for(const auto &label : *labels) {
            written += label->get_name() + ".";
        }
        LOG_ERROR_N(path.identifier)
            << path_error(judged.verdict, written + path.identifier->get_name(), judged.name);
        return 1;
    }

    const auto spell_label = [](Binding *binding, const AST::HierLabel::Ptr &label) {
        binding->spellings.push_back([label](const std::string &name) { label->set_name(name); });
    };
    const AST::Identifier::Ptr id = path.identifier;
    const auto spell_identifier = [&id](Binding *binding) {
        binding->spellings.push_back([id](const std::string &name) { id->set_name(name); });
    };

    std::size_t index = 0;
    for(const AST::HierLabel::Ptr &label : *labels) {
        spelled_by(judged.blocks[index],
                   [label](const std::string &name) { label->set_name(name); });
        if(judged.verdict == PathVerdict::declaration && index == judged.declared_at) {
            spell_label(judged.declaration, label);
        }
        ++index;
    }
    if(judged.verdict == PathVerdict::own_block) {
        labels->pop_front();
        if(labels->empty()) {
            spell_identifier(judged.declaration);
            id->set_hier(nullptr);
        } else {
            spell_label(judged.declaration, labels->front());
        }
    } else if(judged.leaf) {
        spell_identifier(judged.leaf);
    }
    return 0;
}

/// A name that only an inner scope declares is not declared where it is read:
/// a pass that works by name would take it for that declaration.
int ScopeResolver::check_undeclared() const
{
    int ret = 0;
    for(const auto &binding : m_bindings) {
        const auto found = m_undeclared.find(binding->name);
        if(!binding->fixed && found != m_undeclared.end() && !m_implicit.count(binding->name)) {
            LOG_ERROR_N(found->second) << "'" << binding->name << "' is read outside the scope "
                                       << "that declares it (IEEE 1800-2017 §23.9)";
            ret = 1;
        }
    }
    return ret;
}

/// Whether only one of the two scopes is left once the generate conditionals
/// are decided (§27.5): they stand in two arms of one of them.
bool are_alternatives(const Scope *left, const Scope *right)
{
    return std::any_of(left->arms.begin(), left->arms.end(), [right](const Arm &arm) {
        return std::any_of(right->arms.begin(), right->arms.end(), [&arm](const Arm &other) {
            return arm.first == other.first && arm.second != other.second;
        });
    });
}

/// The name given to the same path in the alternatives of @p scope, if any.
std::string name_of_alternative(const SamePath &same_path, const Scope *scope)
{
    for(auto it = same_path.begin(); it != same_path.end();) {
        const auto range = same_path.equal_range(it->first);
        if(std::all_of(range.first, range.second,
                       [scope](const auto &use) { return are_alternatives(use.second, scope); })) {
            return it->first;
        }
        it = range.second;
    }
    return std::string();
}

void ScopeResolver::rename_block(const Scope *scope, const std::string &label)
{
    LOG_DEBUG << "renaming a block '" << scope->label << "' to '" << label << "'";
    for(const auto &spell : scope->spellings) {
        spell(label);
    }
}

bool ScopeResolver::label_is_free(const std::string &label, const Scope *scope) const
{
    const auto users = m_label_users.find(label);
    return users == m_label_users.end() ||
           std::all_of(users->second.begin(), users->second.end(), [scope](const Scope *other) {
               return are_alternatives(other, scope) && path_of(other) == path_of(scope);
           });
}

/// The passes that dissolve the blocks find them by label, and an unnamed
/// generate block adds nothing to a path: a generate block and the outermost
/// block of a process share one set of labels in the module. Those that the
/// module sees keep theirs, which names their declarations in the output
/// (ADR-0018). One inside another block, or hidden in an unnamed region, takes
/// a new label when it meets another, unless only one of the two is left once
/// the conditionals are decided.
void ScopeResolver::assign_module_labels(const std::set<std::string> &fixed)
{
    std::multimap<std::string, const Scope *> declared;
    for(const auto &binding : m_bindings) {
        if(binding->fixed) {
            declared.emplace(binding->name, binding->scope);
        }
    }
    // A name of the module, unless it is declared in an alternative only.
    const auto meets_a_name = [&](const std::string &name, const Scope *scope) {
        if(!fixed.count(name)) {
            return false;
        }
        const auto range = declared.equal_range(name);
        return range.first == range.second ||
               !std::all_of(range.first, range.second, [scope](const auto &use) {
                   return are_alternatives(use.second, scope);
               });
    };

    std::map<std::string, SamePath> alternatives;
    std::vector<const Scope *> inside;
    for(const auto &scope : m_scopes) {
        if(scope->stays || (scope->generated && !scope->label_scope->parent)) {
            m_label_users[scope->label].push_back(scope.get());
            if(scope->generated) {
                alternatives[path_of(scope.get())].emplace(scope->label, scope.get());
                record_block(scope.get(), scope->label);
            }
        } else if(scope->generated || scope->states) {
            inside.push_back(scope.get());
        }
    }
    // The nearest to the module first: a path from another module reads them
    // by fewer labels.
    const auto depth = [](const Scope *scope) {
        const std::string path = path_of(scope);
        return std::count(path.begin(), path.end(), '.');
    };
    std::stable_sort(inside.begin(), inside.end(), [&depth](const Scope *left, const Scope *right) {
        return depth(left) < depth(right);
    });

    std::vector<std::pair<const Scope *, std::string>> renamed;
    for(const Scope *scope : inside) {
        SamePath &same_path = alternatives[path_of(scope)];
        std::string name = name_of_alternative(same_path, scope);
        if(name.empty() || !label_is_free(name, scope)) {
            name = scope->label;
            if(!label_is_free(name, scope) || meets_a_name(name, scope)) {
                name = Analysis::UniqueDeclaration::get_next_identifier(name, m_used);
            }
        }
        m_label_users[name].push_back(scope);
        same_path.emplace(name, scope);
        record_block(scope, name);
        if(name != scope->label) {
            renamed.emplace_back(scope, name);
        }
    }
    for(const auto &change : renamed) {
        rename_block(change.first, change.second);
    }
}

/// The blocks inside a process end in its outermost block, or in the module
/// when that one has no name: there a label must not meet another one, nor a
/// name of the module, @p fixed (IEEE 1800-2017 §3.13, §9.3.5).
///
/// @return the labels, which the local declarations do not take
std::set<std::string> ScopeResolver::assign_labels(const std::set<std::string> &fixed)
{
    std::map<const Scope *, std::set<std::string>> taken_in;
    std::set<std::string> labels;
    for(const auto &scope : m_scopes) {
        if(scope->stays) {
            taken_in[nullptr].insert(scope->label);
            labels.insert(scope->label);
        }
    }
    std::map<std::string, SamePath> alternatives;
    std::vector<std::pair<const Scope *, std::string>> renamed;
    for(const auto &scope : m_scopes) {
        if(!scope->moves) {
            continue;
        }
        const Scope *outermost = outermost_block_of(scope.get());
        const bool in_module = outermost == scope.get() || outermost->label.empty();
        std::set<std::string> &taken = taken_in[in_module ? nullptr : outermost];
        SamePath &same_path = alternatives[path_of(scope.get())];
        std::string name = name_of_alternative(same_path, scope.get());
        if(name.empty()) {
            name = scope->label;
            if(taken.count(name) || fixed.count(name) ||
               (in_module && !label_is_free(name, scope.get()))) {
                name = Analysis::UniqueDeclaration::get_next_identifier(name, m_used);
            }
            taken.insert(name);
            labels.insert(name);
        }
        if(in_module) {
            m_label_users[name].push_back(scope.get());
        }
        same_path.emplace(name, scope.get());
        record_block(scope.get(), name);
        if(name != scope->label) {
            renamed.emplace_back(scope.get(), name);
        }
    }
    for(const auto &change : renamed) {
        rename_block(change.first, change.second);
    }
    return labels;
}

void ScopeResolver::record_block(const Scope *scope, const std::string &label)
{
    const std::string path = recorded_path_of(scope);
    if(path.empty() || (!scope->unordered && is_shadowed(scope))) {
        return;
    }
    const auto inserted =
        m_renamed.emplace(path, ScopeResolution::Block{label, {}, !scope->unordered});
    if(!inserted.second && inserted.first->second.label != label) {
        inserted.first->second.label.clear();
    }
    // Procedural when one of the alternatives of that path is.
    inserted.first->second.procedural |= !scope->unordered;
}

/// For a reader of another module, the blocks and the subroutines no path
/// reaches: the path that would name them if their generate block were not
/// there, unless it names a block that is visible.
void ScopeResolver::record_hidden()
{
    for(const auto &scope : m_scopes) {
        if(!scope->label.empty() && scope->parent && recorded_path_of(scope.get()).empty() &&
           !is_shadowed(scope.get())) {
            ScopeResolution::Block block;
            block.hidden = true;
            m_renamed.emplace(path_of(scope.get()), block);
        }
    }
}

void ScopeResolver::assign_names()
{
    for(const auto &scope : m_scopes) {
        if(!scope->label.empty() && !scope->moves && !scope->generated && !scope->states) {
            record_block(scope.get(), scope->label);
        }
    }
    std::set<std::string> taken = m_free;
    for(const auto &binding : m_bindings) {
        if(binding->fixed) {
            taken.insert(binding->name);
        }
    }
    assign_module_labels(taken);
    const std::set<std::string> labels = assign_labels(taken);
    taken.insert(labels.begin(), labels.end());

    std::set<std::string> indices;
    // The generate blocks of one path are the alternatives of a generate
    // conditional (§27.5): a path reads the one that is selected, so a
    // declaration has the same name in all of them. Two blocks of one path
    // that are not alternatives are just two blocks.
    std::map<std::pair<std::string, std::string>, SamePath> alternatives;

    for(const auto &binding : m_bindings) {
        if(binding->fixed) {
            continue;
        }
        const Scope *scope = binding->scope;
        std::string name = binding->name;
        SamePath *same_path = nullptr;
        std::string alternative;
        if(!scope->label.empty()) {
            same_path = &alternatives[{path_of(scope), binding->name}];
            alternative = name_of_alternative(*same_path, scope);
        }
        if(!alternative.empty()) {
            name = alternative;
        } else if(binding->index) {
            if(taken.count(name) || lookup(scope->parent, name)) {
                name = Analysis::UniqueDeclaration::get_next_identifier(name, m_used);
            }
            indices.insert(name);
        } else {
            if(taken.count(name) || indices.count(name)) {
                name = Analysis::UniqueDeclaration::get_next_identifier(name, m_used);
            }
            taken.insert(name);
        }
        if(!scope->label.empty()) {
            same_path->emplace(name, scope);
            const auto block = m_renamed.find(recorded_path_of(scope));
            if(block != m_renamed.end()) {
                const auto inserted = block->second.names.emplace(binding->name, name);
                if(!inserted.second && inserted.first->second != name) {
                    inserted.first->second.clear();
                }
            }
        }
        if(name != binding->name) {
            LOG_DEBUG << "renaming a local '" << binding->name << "' to '" << name << "'";
            for(const auto &spell : binding->spellings) {
                spell(name);
            }
        }
    }
}

void ScopeResolver::collect_members(const AST::Node::Ptr &node)
{
    if(!node) {
        return;
    }
    if(node->is_node_type(AST::NodeType::Member)) {
        m_members.insert(AST::cast_to<AST::Member>(node)->get_name());
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const auto &child : *children) {
        collect_members(child);
    }
}

bool ScopeResolver::is_added(const AST::Node::Ptr &item) const
{
    return item && ((item->is_node_type(AST::NodeType::Function) &&
                     m_added.count(AST::cast_to<AST::Function>(item)->get_name())) ||
                    (item->is_node_type(AST::NodeType::Task) &&
                     m_added.count(AST::cast_to<AST::Task>(item)->get_name())));
}

int ScopeResolver::run(const AST::Module::Ptr &module)
{
    m_module_name = module->get_name();
    if(Analysis::UniqueDeclaration::analyze(AST::to_node(module), m_used)) {
        LOG_ERROR_N(module) << "failed to analyze declarations";
        return 1;
    }
    collect_members(AST::to_node(module));
    m_has_machine = Analysis::Module::has_veriparse_fsm_mark(AST::to_node(module));

    Scope *root = open(nullptr, "", true);
    if(module->get_params()) {
        for(const auto &param : *module->get_params()) {
            if(declare(AST::to_node(param), root)) {
                return 1;
            }
        }
    }
    if(module->get_ports()) {
        for(const auto &port : *module->get_ports()) {
            if(declare(AST::to_node(port), root)) {
                return 1;
            }
        }
    }
    if(declare_all(module->get_items(), root)) {
        return 1;
    }
    // A name is kept by the first scope that declares it.
    const AST::Node::ListPtr children = module->get_children();
    for(const bool added : {false, true}) {
        for(const auto &child : *children) {
            if(is_added(child) == added && visit(child, root)) {
                return 1;
            }
        }
    }
    int refused = 0;
    for(const auto &path : m_paths) {
        refused += bind_path(path);
    }
    if(refused) {
        return 1;
    }
    for(const auto &path : m_disables) {
        bind_disable(path);
    }
    if(check_undeclared()) {
        return 1;
    }
    assign_names();
    record_hidden();
    return 0;
}

} // namespace

int ScopeResolution::process(AST::Node::Ptr node, AST::Node::Ptr parent)
{
    if(!node) {
        return 0;
    }
    if(!node->is_node_type(AST::NodeType::Module)) {
        return recurse_in_childs(node);
    }
    ScopeResolver resolver(m_added);
    if(resolver.run(AST::cast_to<AST::Module>(node))) {
        return 1;
    }
    m_renamed = resolver.take_renamed();
    return 0;
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
