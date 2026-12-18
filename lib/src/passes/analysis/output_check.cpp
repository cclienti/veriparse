// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/analysis/output_check.hpp>

#include <veriparse/AST/node_cast.hpp>
#include <veriparse/AST/nodes.hpp>
#include <veriparse/logger/logger.hpp>

#include <iterator>
#include <map>
#include <set>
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
        collect_blocks(node);
        check_block_names(node, nullptr);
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

    /// A block name is declared once in its scope (IEEE 1800-2017 3.13).
    /// @p names holds the block names of the scope `node` stands in, or is
    /// null where that scope is not followed. Only the two plain cases are
    /// followed, so a legal design is never rejected: the items of a module,
    /// through its procedures, and the statements of one block.
    void check_block_names(const AST::Node::Ptr &node, std::set<std::string> *names)
    {
        if(!node) {
            return;
        }
        std::set<std::string> own;
        std::set<std::string> *below = nullptr;
        if(node->is_node_type(AST::NodeType::Block) ||
           node->is_node_type(AST::NodeType::ParallelBlock)) {
            const std::string &name = node->is_node_type(AST::NodeType::Block)
                                          ? AST::cast_to<AST::Block>(node)->get_scope()
                                          : AST::cast_to<AST::ParallelBlock>(node)->get_scope();
            if(names && !name.empty() && !names->insert(name).second) {
                fail(node, std::string() + "block '" + name +
                               "' is declared twice in one scope of the output");
            }
            below = &own;
        } else if(node->is_node_type(AST::NodeType::Module) ||
                  node->is_node_type(AST::NodeType::Interface)) {
            below = &own;
        } else if(node->is_node_category(AST::NodeType::Always) ||
                  node->is_node_type(AST::NodeType::Initial)) {
            below = names;
        }
        const AST::Node::ListPtr children = node->get_children();
        if(children) {
            for(const AST::Node::Ptr &child : *children) {
                check_block_names(child, below);
            }
        }
    }

    /// Record what each named block declares, for the names a hierarchical
    /// path reaches through it. Blocks sharing a name are merged, which
    /// over-approximates and never rejects a legal reference. A name an
    /// instance has too is not followed: the path may go into the instance.
    void collect_blocks(const AST::Node::Ptr &node)
    {
        if(!node) {
            return;
        }
        if(node->is_node_type(AST::NodeType::Instance)) {
            m_instances.insert(AST::cast_to<AST::Instance>(node)->get_name());
        }
        std::string name;
        AST::Node::ListPtr statements;
        if(node->is_node_type(AST::NodeType::Block)) {
            name = AST::cast_to<AST::Block>(node)->get_scope();
            statements = AST::cast_to<AST::Block>(node)->get_statements();
        } else if(node->is_node_type(AST::NodeType::ParallelBlock)) {
            name = AST::cast_to<AST::ParallelBlock>(node)->get_scope();
            statements = AST::cast_to<AST::ParallelBlock>(node)->get_statements();
        }
        if(!name.empty()) {
            Scope &members = m_blocks[name];
            bind_items(members, statements);
            if(statements) {
                for(const AST::Node::Ptr &item : *statements) {
                    bind_scope_names(members, item);
                }
            }
        }
        const AST::Node::ListPtr children = node->get_children();
        if(children) {
            for(const AST::Node::Ptr &child : *children) {
                collect_blocks(child);
            }
        }
    }

    /// Follow a hierarchical path through the named blocks it names: each
    /// step must be declared by the block before it. A step through
    /// anything else (a kept instance) ends the check.
    void check_path(const AST::Identifier::Ptr &ident)
    {
        const auto &labels = ident->get_hier()->get_labellist();
        for(auto it = labels->cbegin(); it != labels->cend(); ++it) {
            const auto block = m_blocks.find((*it)->get_name());
            if(block == m_blocks.end() || m_instances.count((*it)->get_name()) != 0) {
                return;
            }
            const auto next = std::next(it);
            const std::string &member =
                next == labels->cend() ? ident->get_name() : (*next)->get_name();
            if(block->second.count(member) == 0) {
                fail(ident, std::string() + "'" + member + "' is not declared in block '" +
                                (*it)->get_name() + "' of the output");
                return;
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
        // A hierarchical name may start at the name of the module that
        // holds it (IEEE 1800-2017 23.8), unless the module declares that
        // name itself.
        scope.emplace(def->get_name(), Kind::scope);
        m_blocks[def->get_name()].insert(scope.cbegin(), scope.cend());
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
        // A variable the header declares is local to the loop (IEEE
        // 1800-2017 12.7.1); any other must be declared around it.
        Scope scope;
        const auto &pre = loop->get_pre();
        if(pre && pre->get_left() && pre->get_left()->get_var() &&
           pre->get_left()->get_var()->is_node_type(AST::NodeType::Identifier)) {
            const auto &var = AST::cast_to<AST::Identifier>(pre->get_left()->get_var());
            switch(loop->get_var_decl()) {
            case AST::ForStatement::Var_declEnum::GENVAR:
                scope[var->get_name()] = Kind::constant;
                break;
            case AST::ForStatement::Var_declEnum::INT:
            case AST::ForStatement::Var_declEnum::INTEGER:
                scope[var->get_name()] = Kind::value;
                break;
            default:
                break;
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
        if(kind && is_hier && *kind == Kind::scope) {
            check_path(ident);
        }
    }

    /// A `disable` names a block or a task (IEEE 1800-2017 §9.6.2). A named
    /// block inside another one is dissolved into it, and the statement is
    /// then left without a target.
    void check_disable(const AST::Disable::Ptr &disable)
    {
        const AST::Node::Ptr dest = disable->get_dest();
        if(!dest || !dest->is_node_type(AST::NodeType::Identifier)) {
            walk_children(disable, false);
            return;
        }
        const auto &ident = AST::cast_to<AST::Identifier>(dest);
        const auto &hier = ident->get_hier();
        const bool is_hier = hier && hier->get_labellist() && !hier->get_labellist()->empty();
        if(is_hier || lookup(ident->get_name())) {
            check_name(ident, false);
            return;
        }
        fail(ident, std::string() + "disable of '" + ident->get_name() +
                        "': no block or task of that name is in the output; a named block "
                        "inside another one is dissolved, and a disable statement of it "
                        "is not supported");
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
        case AST::NodeType::Disable:
            check_disable(AST::cast_to<AST::Disable>(node));
            break;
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
    /// Named block → the names it declares.
    std::map<std::string, Scope> m_blocks;
    /// The names of the instances kept in the output.
    std::set<std::string> m_instances;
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
