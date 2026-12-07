// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/branch_selection.hpp>
#include <veriparse/passes/transformations/ast_replace.hpp>
#include <veriparse/passes/transformations/annotate_declaration.hpp>
#include <veriparse/passes/transformations/expression_evaluation.hpp>
#include <veriparse/passes/transformations/unbased_unsized.hpp>
#include <veriparse/generators/verilog_generator.hpp>
#include <veriparse/logger/logger.hpp>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

namespace
{

// Width of an evaluated integral constant: an unsized number is 32 bits
// (IEEE 1800-2017 §5.7.1); anything else contributes no width.
std::uint64_t constant_width(const AST::Node::Ptr &value)
{
    if(!value || !value->is_node_type(AST::NodeType::IntConstN)) {
        return 1;
    }
    const int size = AST::cast_to<AST::IntConstN>(value)->get_size();
    return size < 0 ? 32 : static_cast<std::uint64_t>(size);
}

} // namespace

BranchSelection::BranchSelection(const FunctionMap &function_map) : m_function_map(function_map) {}

namespace
{

using RenameMap = std::map<std::string, std::string>;

// The declarations a block item list makes in its own scope, attributes
// (a Pragmalist around the item) looked through.
void collect_own_declarations(const AST::Node::ListPtr &items,
                              std::vector<AST::Declaration::Ptr> &out)
{
    if(!items) {
        return;
    }
    for(const AST::Node::Ptr &item : *items) {
        if(!item) {
            continue;
        }
        if(item->is_node_category(AST::NodeType::Declaration)) {
            out.push_back(AST::cast_to<AST::Declaration>(item));
        } else if(item->is_node_type(AST::NodeType::Pragmalist)) {
            collect_own_declarations(AST::cast_to<AST::Pragmalist>(item)->get_statements(), out);
        }
    }
}

// The names a nested scope declares for itself, which hide the renamed ones
// inside it.
std::vector<std::string> names_hidden_by(const AST::Node::Ptr &node)
{
    std::vector<std::string> names;
    std::vector<AST::Declaration::Ptr> decls;
    if(node->is_node_type(AST::NodeType::Block)) {
        collect_own_declarations(AST::cast_to<AST::Block>(node)->get_statements(), decls);
    } else if(node->is_node_type(AST::NodeType::ParallelBlock)) {
        collect_own_declarations(AST::cast_to<AST::ParallelBlock>(node)->get_statements(), decls);
    } else if(node->is_node_type(AST::NodeType::Function) ||
              node->is_node_type(AST::NodeType::Task)) {
        const bool is_function = node->is_node_type(AST::NodeType::Function);
        const auto args = is_function ? AST::cast_to<AST::Function>(node)->get_args()
                                      : AST::cast_to<AST::Task>(node)->get_args();
        if(args) {
            for(const auto &arg : *args) {
                decls.push_back(arg);
            }
        }
        collect_own_declarations(is_function ? AST::cast_to<AST::Function>(node)->get_statements()
                                             : AST::cast_to<AST::Task>(node)->get_statements(),
                                 decls);
        if(is_function) {
            names.push_back(AST::cast_to<AST::Function>(node)->get_name());
        }
    }
    for(const auto &decl : decls) {
        names.push_back(decl->get_name());
    }
    return names;
}

// Renames the unscoped identifiers under `node` that bind to a renamed
// declaration, except where a nested scope declares the name again.
void rename_references(const AST::Node::Ptr &node, const RenameMap &renames)
{
    if(!node) {
        return;
    }
    if(node->is_node_type(AST::NodeType::Identifier)) {
        const auto &id = AST::cast_to<AST::Identifier>(node);
        const auto &scope = id->get_scope();
        if(!id->get_hier() && (!scope || scope->empty())) {
            const auto it = renames.find(id->get_name());
            if(it != renames.end()) {
                id->set_name(it->second);
            }
        }
        return;
    }
    const std::vector<std::string> hidden = names_hidden_by(node);
    const RenameMap *active = &renames;
    RenameMap narrowed;
    if(!hidden.empty()) {
        narrowed = renames;
        for(const auto &name : hidden) {
            narrowed.erase(name);
        }
        active = &narrowed;
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        rename_references(child, *active);
    }
}

// Every declaration name under `node`, those local to a subroutine or a
// block included: a renamed declaration must not take any of them.
void collect_all_declared(const AST::Node::Ptr &node,
                          Analysis::UniqueDeclaration::IdentifierSet &out)
{
    if(!node) {
        return;
    }
    if(node->is_node_category(AST::NodeType::Declaration)) {
        out.insert(AST::cast_to<AST::Declaration>(node)->get_name());
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        collect_all_declared(child, out);
    }
}

// A process or a subroutine: the conditionals inside it are procedural.
bool is_procedural_context(const AST::Node::Ptr &node)
{
    switch(node->get_node_type()) {
    case AST::NodeType::Initial:
    case AST::NodeType::Always:
    case AST::NodeType::AlwaysFF:
    case AST::NodeType::AlwaysComb:
    case AST::NodeType::AlwaysLatch:
    case AST::NodeType::Function:
    case AST::NodeType::Task:
        return true;
    default:
        return false;
    }
}

} // namespace

int BranchSelection::run(AST::Node::Ptr node)
{
    m_declared.clear();
    m_unnamed_blocks = 0;
    m_procedural_depth = 0;
    m_localized.clear();
    if(Analysis::UniqueDeclaration::analyze(node, m_declared)) {
        return 1;
    }
    collect_all_declared(node, m_declared);
    m_dissolved.clear();
    m_ambiguous.clear();
    const int ret = process(node, nullptr);
    if(ret == 0 && !m_dissolved.empty()) {
        rename_block_references(node);
    }
    return ret;
}

BranchSelection::Dissolved BranchSelection::dissolved() const
{
    Dissolved result = m_dissolved;
    for(const std::string &name : m_ambiguous) {
        result.erase(name);
    }
    return result;
}

void BranchSelection::rename_block_references(const AST::Node::Ptr &node) const
{
    if(!node) {
        return;
    }
    if(node->is_node_type(AST::NodeType::Identifier)) {
        const auto &id = AST::cast_to<AST::Identifier>(node);
        const auto &hier = id->get_hier();
        const auto labels = hier ? hier->get_labellist() : nullptr;
        // A dissolved block left its content in the enclosing scope (IEEE
        // 1800-2017 23.6): the path loses that label, and a declaration of
        // the block is reached by its new name.
        while(labels && !labels->empty()) {
            const auto &label = labels->front();
            const auto block = m_dissolved.find(label->get_name());
            if(block == m_dissolved.end() || label->get_loop() ||
               m_ambiguous.count(label->get_name())) {
                break;
            }
            if(labels->size() == 1) {
                const auto renamed = block->second.find(id->get_name());
                if(renamed == block->second.end()) {
                    break;
                }
                id->set_name(renamed->second);
                id->set_hier(nullptr);
                break;
            }
            labels->pop_front();
        }
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        rename_block_references(child);
    }
}

void BranchSelection::localize_declarations(const AST::Node::Ptr &branch)
{
    if(m_procedural_depth != 0 || !branch || !branch->is_node_type(AST::NodeType::Block) ||
       !m_localized.insert(branch).second) {
        return;
    }
    const auto &block = AST::cast_to<AST::Block>(branch);
    std::vector<AST::Declaration::Ptr> decls;
    collect_own_declarations(block->get_statements(), decls);
    if(!block->get_scope().empty() &&
       !m_dissolved.emplace(block->get_scope(), RenameMap()).second) {
        m_ambiguous.insert(block->get_scope());
    }
    if(decls.empty()) {
        return;
    }

    std::string prefix = block->get_scope();
    if(prefix.empty()) {
        prefix = "genblk" + std::to_string(++m_unnamed_blocks);
    }

    RenameMap renames;
    for(const auto &decl : decls) {
        const std::string name = decl->get_name();
        std::string renamed = prefix + "__" + name;
        if(Analysis::UniqueDeclaration::identifier_declaration_exists(renamed, m_declared)) {
            renamed = Analysis::UniqueDeclaration::get_unique_identifier(renamed, m_declared);
        } else {
            m_declared.emplace(renamed);
        }
        LOG_DEBUG_N(decl) << "dissolving block '" << prefix << "': " << name << " -> " << renamed;
        decl->set_name(renamed);
        renames.emplace(name, renamed);
    }
    if(!block->get_scope().empty()) {
        m_dissolved[block->get_scope()] = renames;
    }
    const AST::Node::ListPtr children = block->get_children();
    for(const AST::Node::Ptr &child : *children) {
        rename_references(child, renames);
    }
}

int BranchSelection::process(AST::Node::Ptr node, AST::Node::Ptr parent)
{
    if(!node) {
        return 0;
    }

    if(is_procedural_context(node)) {
        ++m_procedural_depth;
        const int ret = recurse_in_childs(node);
        --m_procedural_depth;
        return ret;
    }

    if(node->is_node_type(AST::NodeType::IfStatement)) {
        const auto &if_node = AST::cast_to<AST::IfStatement>(node);
        const auto &cond_node =
            ExpressionEvaluation(m_function_map).evaluate_node(if_node->get_cond());

        if(cond_node) {
            if(cond_node->is_node_type(AST::NodeType::IntConstN)) {
                const AST::Node::Ptr selected =
                    AST::cast_to<AST::IntConstN>(cond_node)->get_value() != 0
                        ? if_node->get_true_statement()
                        : if_node->get_false_statement();
                localize_declarations(selected);
                pickup_statements(parent, node, selected);
                // Recurse in branch selected to find nested statements to
                // process.
                return recurse_in_childs(parent);
            }
        }
    } else if(node->is_node_category(AST::NodeType::CaseStatement)) {
        const auto &case_stmt_node = AST::cast_to<AST::CaseStatement>(node);
        auto comp_value =
            ExpressionEvaluation(m_function_map).evaluate_node(case_stmt_node->get_comp());

        if(comp_value) {
            // The case expression and every item are sized to the longest of
            // them (IEEE 1800-2017 §12.5): an unbased unsized item takes that
            // width.
            std::uint64_t width = constant_width(comp_value);
            for(const auto &cases_node : *case_stmt_node->get_caselist()) {
                const auto &conds = cases_node->get_cond();
                if(!conds) {
                    continue;
                }
                for(const auto &cond : *conds) {
                    if(cond && !cond->is_node_type(AST::NodeType::UnbasedUnsizedConst)) {
                        width = std::max(
                            width, constant_width(
                                       ExpressionEvaluation(m_function_map).evaluate_node(cond)));
                    }
                }
            }

            // Each of them is then evaluated at that width.
            comp_value = ExpressionEvaluation(m_function_map)
                             .evaluate_node_at(case_stmt_node->get_comp(), width);

            AST::Node::Ptr selected_case = nullptr;
            bool unresolved = false;

            for(const auto &cases_node : *case_stmt_node->get_caselist()) {
                const auto &conds = cases_node->get_cond();
                bool stop = false;

                // Default case. It must be used when no normal case
                // matched. So we keep the pointer to the node, and we
                // will analyze it at the end.
                if(!conds) {
                    selected_case = cases_node->get_statement();
                    continue;
                }

                // Normal case
                for(const auto &cond : *conds) {
                    AST::Node::Ptr cond_value;
                    if(cond && cond->is_node_type(AST::NodeType::UnbasedUnsizedConst)) {
                        cond_value = UnbasedUnsized::sized(
                            AST::cast_to<AST::UnbasedUnsizedConst>(cond), width, false);
                    } else {
                        cond_value =
                            ExpressionEvaluation(m_function_map).evaluate_node_at(cond, width);
                    }
                    // An item with x or z bits never matches a known value.
                    if((cond && cond->is_node_type(AST::NodeType::IntConst)) ||
                       (cond_value && cond_value->is_node_type(AST::NodeType::IntConst))) {
                        continue;
                    }
                    AST::Node::Ptr result;
                    if(comp_value && cond_value) {
                        const auto &equal_node = std::make_shared<AST::Eq>(
                            comp_value, cond_value, cases_node->get_filename(),
                            cases_node->get_line());
                        result = ExpressionEvaluation(m_function_map).evaluate_node(equal_node);
                    }
                    if(!result || !result->is_node_type(AST::NodeType::IntConstN)) {
                        // An item that does not evaluate may be the one that
                        // matches: no branch can be chosen.
                        unresolved = true;
                        break;
                    }
                    if(AST::cast_to<AST::IntConstN>(result)->get_value() != 0) {
                        stop = true;
                        break;
                    }
                }

                if(unresolved) {
                    selected_case = nullptr;
                    break;
                }

                if(stop) {
                    selected_case = cases_node->get_statement();
                    break;
                }
            }

            if(selected_case) {
                localize_declarations(selected_case);
                pickup_statements(parent, node, selected_case);
                // Recurse in branch selected to find nested statements to process.
                return recurse_in_childs(parent);
            }
        }
    }

    return recurse_in_childs(node);
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
