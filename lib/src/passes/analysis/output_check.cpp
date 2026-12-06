// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/analysis/output_check.hpp>

#include <veriparse/AST/node_cast.hpp>
#include <veriparse/AST/nodes.hpp>
#include <veriparse/logger/logger.hpp>

#include <map>
#include <string>
#include <vector>

namespace Veriparse
{
namespace Passes
{
namespace Analysis
{

namespace
{

/// What a bound name declares, as far as the checks need to know.
enum class Kind
{
    value,      ///< variable, net, port, subroutine argument
    constant,   ///< parameter, genvar, loop variable, enum item
    subroutine, ///< function or task
    scope       ///< named block or instance: the root of a hierarchical name
};

using Scope = std::map<std::string, Kind>;

class OutputChecker
{
public:
    int run(const AST::Node::Ptr &node)
    {
        walk(node, false);
        return m_violations;
    }

private:
    /// Bind the name(s) one scope item declares. A generate region is no
    /// scope (§27.3): its items bind in the scope that holds it.
    void bind_item(Scope &scope, const AST::Node::Ptr &item)
    {
        if(!item) {
            return;
        }
        if(item->is_node_category(AST::NodeType::Declaration)) {
            if(item->is_node_type(AST::NodeType::Typedef) ||
               item->is_node_type(AST::NodeType::TypeParam) ||
               item->is_node_type(AST::NodeType::NetTypeDecl)) {
                return;
            }
            const auto &decl = AST::cast_to<AST::Declaration>(item);
            scope[decl->get_name()] =
                item->is_node_type(AST::NodeType::Param) ? Kind::constant : Kind::value;
            bind_enum_items(scope, decl->get_type());
            return;
        }
        switch(item->get_node_type()) {
        case AST::NodeType::Genvar:
            scope[AST::cast_to<AST::Genvar>(item)->get_name()] = Kind::constant;
            break;
        case AST::NodeType::Function:
            scope[AST::cast_to<AST::Function>(item)->get_name()] = Kind::subroutine;
            break;
        case AST::NodeType::Task:
            scope[AST::cast_to<AST::Task>(item)->get_name()] = Kind::subroutine;
            break;
        case AST::NodeType::GenerateStatement:
            bind_items(scope, AST::cast_to<AST::GenerateStatement>(item)->get_items());
            break;
        case AST::NodeType::Pragmalist:
            // Attributes decorate the declarations they hold; no scope.
            bind_items(scope, AST::cast_to<AST::Pragmalist>(item)->get_statements());
            break;
        case AST::NodeType::Port: {
            // A non-ANSI port or subroutine argument, declared in the body.
            const auto &port = AST::cast_to<AST::Port>(item);
            scope.emplace(port->get_name(), Kind::value);
            bind_item(scope, port->get_decl());
            break;
        }
        default:
            break;
        }
    }

    void bind_items(Scope &scope, const AST::Node::ListPtr &items)
    {
        if(items) {
            for(const AST::Node::Ptr &item : *items) {
                bind_item(scope, item);
            }
        }
    }

    /// The items of an inline enum type are names of the declaring scope
    /// (§6.19).
    void bind_enum_items(Scope &scope, const AST::DataType::Ptr &type)
    {
        if(!type || !type->is_node_type(AST::NodeType::EnumType)) {
            return;
        }
        const auto &items = AST::cast_to<AST::EnumType>(type)->get_items();
        if(items) {
            for(const AST::EnumItem::Ptr &item : *items) {
                scope[item->get_name()] = Kind::constant;
            }
        }
    }

    /// Named blocks and instances anywhere below `node` are reachable by a
    /// hierarchical name from the whole module (§23.6): bind them all in
    /// the module scope, which over-approximates and never rejects a legal
    /// reference.
    void bind_scope_names(Scope &scope, const AST::Node::Ptr &node)
    {
        if(!node) {
            return;
        }
        switch(node->get_node_type()) {
        case AST::NodeType::Block:
            bind_scope_name(scope, AST::cast_to<AST::Block>(node)->get_scope());
            break;
        case AST::NodeType::ParallelBlock:
            bind_scope_name(scope, AST::cast_to<AST::ParallelBlock>(node)->get_scope());
            break;
        case AST::NodeType::SingleStatement:
            bind_scope_name(scope, AST::cast_to<AST::SingleStatement>(node)->get_scope());
            break;
        case AST::NodeType::Instance:
            bind_scope_name(scope, AST::cast_to<AST::Instance>(node)->get_name());
            break;
        default:
            break;
        }
        const AST::Node::ListPtr children = node->get_children();
        if(children) {
            for(const AST::Node::Ptr &child : *children) {
                bind_scope_names(scope, child);
            }
        }
    }

    static void bind_scope_name(Scope &scope, const std::string &name)
    {
        if(!name.empty()) {
            scope.emplace(name, Kind::scope);
        }
    }

    const Kind *lookup(const std::string &name) const
    {
        for(auto it = m_scopes.rbegin(); it != m_scopes.rend(); ++it) {
            const auto found = it->find(name);
            if(found != it->end()) {
                return &found->second;
            }
        }
        return nullptr;
    }

    void walk_children(const AST::Node::Ptr &node, bool constant)
    {
        const AST::Node::ListPtr children = node->get_children();
        if(children) {
            for(const AST::Node::Ptr &child : *children) {
                walk(child, constant);
            }
        }
    }

    void walk_in_scope(Scope scope, const AST::Node::Ptr &node)
    {
        m_scopes.push_back(std::move(scope));
        walk_children(node, false);
        m_scopes.pop_back();
    }

    template <typename Definition> void walk_definition(const AST::Node::Ptr &node)
    {
        const auto &def = AST::cast_to<Definition>(node);
        Scope scope;
        if(def->get_params()) {
            for(const AST::Declaration::Ptr &param : *def->get_params()) {
                bind_item(scope, param);
            }
        }
        if(def->get_ports()) {
            for(const AST::Port::Ptr &port : *def->get_ports()) {
                scope.emplace(port->get_name(), Kind::value);
                bind_item(scope, port->get_decl());
            }
        }
        bind_items(scope, def->get_items());
        bind_scope_names(scope, node);
        walk_in_scope(std::move(scope), node);
    }

    void walk_subroutine(const AST::Node::Ptr &node, const std::string &name,
                         const AST::Arg::ListPtr &args, const AST::Node::ListPtr &statements)
    {
        // The subroutine's own name is its implicit return variable.
        Scope scope;
        scope[name] = Kind::value;
        if(args) {
            for(const AST::Arg::Ptr &arg : *args) {
                bind_item(scope, arg);
            }
        }
        bind_items(scope, statements);
        walk_in_scope(std::move(scope), node);
    }

    void walk_for(const AST::ForStatement::Ptr &loop)
    {
        // `for (int i = 0; ...)` and `for (genvar i = 0; ...)` carry no
        // declaration of the variable, so a loop that is still there has
        // lost it. The name is bound all the same, to report it once.
        Scope scope;
        const auto &pre = loop->get_pre();
        if(pre && pre->get_left() && pre->get_left()->get_var() &&
           pre->get_left()->get_var()->is_node_type(AST::NodeType::Identifier)) {
            const auto &var = AST::cast_to<AST::Identifier>(pre->get_left()->get_var());
            if(!lookup(var->get_name())) {
                fail(loop, std::string() + "loop variable '" + var->get_name() +
                               "' has no declaration in the output: a loop that is not "
                               "unrolled must declare its variable outside its header");
                scope[var->get_name()] = Kind::constant;
            }
        }
        walk_in_scope(std::move(scope), loop);
    }

    void check_name(const AST::Identifier::Ptr &ident, bool constant)
    {
        if(ident->get_scope() && !ident->get_scope()->empty()) {
            fail(ident, std::string() + "'" + ident->get_scope()->front()->get_name() +
                            "::" + ident->get_name() + "' is still package-scoped in the output");
            return;
        }
        // A hierarchical name resolves from its first label.
        const auto &hier = ident->get_hier();
        const bool is_hier = hier && hier->get_labellist() && !hier->get_labellist()->empty();
        const std::string &root =
            is_hier ? hier->get_labellist()->front()->get_name() : ident->get_name();
        const Kind *kind = lookup(root);
        if(!kind) {
            fail(ident, std::string() + "'" + root + "' is not declared in the output");
        } else if(constant && !is_hier && *kind == Kind::value) {
            fail(ident,
                 std::string() + "'" + root + "' is not a constant, in a cast size or a dimension");
        }
    }

    void walk(const AST::Node::Ptr &node, bool constant)
    {
        if(!node) {
            return;
        }

        if(node->is_node_category(AST::NodeType::Dimension)) {
            // Dimension bounds are constant expressions (§7.4).
            walk_children(node, true);
            return;
        }
        if(node->is_node_category(AST::NodeType::Identifier)) {
            // Identifier, and the calls that derive from it.
            check_name(AST::cast_to<AST::Identifier>(node), constant);
            walk_children(node, constant);
            return;
        }

        switch(node->get_node_type()) {
        case AST::NodeType::Module:
            walk_definition<AST::Module>(node);
            break;
        case AST::NodeType::Interface:
            walk_definition<AST::Interface>(node);
            break;
        case AST::NodeType::Function: {
            const auto &function = AST::cast_to<AST::Function>(node);
            walk_subroutine(node, function->get_name(), function->get_args(),
                            function->get_statements());
            break;
        }
        case AST::NodeType::Task: {
            const auto &task = AST::cast_to<AST::Task>(node);
            walk_subroutine(node, task->get_name(), task->get_args(), task->get_statements());
            break;
        }
        case AST::NodeType::Block: {
            Scope scope;
            bind_items(scope, AST::cast_to<AST::Block>(node)->get_statements());
            walk_in_scope(std::move(scope), node);
            break;
        }
        case AST::NodeType::ParallelBlock: {
            Scope scope;
            bind_items(scope, AST::cast_to<AST::ParallelBlock>(node)->get_statements());
            walk_in_scope(std::move(scope), node);
            break;
        }
        case AST::NodeType::ForStatement:
            walk_for(AST::cast_to<AST::ForStatement>(node));
            break;
        case AST::NodeType::SizeCast: {
            // The size is a constant expression (§6.24.1); the operand is not.
            const auto &cast = AST::cast_to<AST::SizeCast>(node);
            walk(cast->get_size(), true);
            walk(cast->get_expr(), constant);
            break;
        }
        case AST::NodeType::SystemCall:
            // A query such as $bits(v) is constant whatever v is.
            walk_children(node, false);
            break;
        case AST::NodeType::Pragma:
            // Attribute values are not references.
            break;
        case AST::NodeType::NamedType:
            fail(node, std::string() + "type name '" +
                           AST::cast_to<AST::NamedType>(node)->get_name() +
                           "' is left in the output");
            break;
        case AST::NodeType::Typedef:
            fail(node, std::string() + "typedef '" + AST::cast_to<AST::Typedef>(node)->get_name() +
                           "' is left in the output");
            break;
        case AST::NodeType::TypeParam:
            fail(node, std::string() + "type parameter '" +
                           AST::cast_to<AST::TypeParam>(node)->get_name() +
                           "' is left in the output");
            break;
        case AST::NodeType::Import:
            fail(node, std::string() + "import of package '" +
                           AST::cast_to<AST::Import>(node)->get_package() +
                           "' is left in the output");
            break;
        default:
            walk_children(node, constant);
            break;
        }
    }

    void fail(const AST::Node::Ptr &node, const std::string &message)
    {
        ++m_violations;
        LOG_ERROR_N(node) << message;
    }

private:
    std::vector<Scope> m_scopes;
    int m_violations{0};
};

} // namespace

int OutputCheck::check(const AST::Node::Ptr &node)
{
    if(!node) {
        return 0;
    }
    return OutputChecker().run(node);
}

} // namespace Analysis
} // namespace Passes
} // namespace Veriparse
