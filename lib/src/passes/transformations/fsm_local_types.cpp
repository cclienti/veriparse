// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/fsm_local_types.hpp>
#include <veriparse/passes/transformations/subroutine_port_normalizer.hpp>
#include <veriparse/passes/transformations/unbased_unsized.hpp>
#include "implicit_fsm_detail.hpp"

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

using namespace FsmDetail;

namespace
{

/// What the select @p node is applied to.
AST::Node::Ptr select_operand(const AST::Node::Ptr &node)
{
    const AST::Node::ListPtr children = node->get_children();
    const AST::Identifier::Ptr base = select_base(node);
    for(const AST::Node::Ptr &child : *children) {
        if(base && child == AST::to_node(base)) {
            return child;
        }
    }
    return nullptr;
}

} // namespace

int FsmLocalTypes::process(AST::Node::Ptr node, AST::Node::Ptr parent)
{
    if(!node) {
        return 0;
    }
    if(!node->is_node_type(AST::NodeType::Module)) {
        return recurse_in_childs(node);
    }
    return process_module(AST::cast_to<AST::Module>(node));
}

int FsmLocalTypes::process_module(const AST::Module::Ptr &module)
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
    if(SubroutinePortNormalizer().run(AST::to_node(module))) {
        return 1;
    }

    m_locals.clear();
    std::map<std::string, AST::Task::Ptr> tasks;
    const auto task_nodes = Analysis::Module::get_task_nodes(AST::to_node(module));
    if(task_nodes) {
        for(const auto &task : *task_nodes) {
            tasks[task->get_name()] = task;
        }
    }
    std::set<std::string> called;
    for(const auto &initial : initials) {
        if(process_locals(initial->get_statement())) {
            return 1;
        }
        collect_call_names(AST::to_node(initial), called);
    }
    // The tasks the processes reach, at any depth.
    std::set<std::string> done;
    while(!called.empty()) {
        const std::string name = *called.begin();
        called.erase(called.begin());
        const auto task = tasks.find(name);
        if(task == tasks.end() || !done.insert(name).second) {
            continue;
        }
        if(process_task(task->second)) {
            return 1;
        }
        collect_call_names(AST::to_node(task->second), called);
    }
    return 0;
}

int FsmLocalTypes::process_task(const AST::Task::Ptr &task)
{
    if(task->get_args()) {
        for(const auto &arg : *task->get_args()) {
            if(process_declaration(arg)) {
                return 1;
            }
        }
    }
    if(task->get_statements()) {
        for(const auto &statement : *task->get_statements()) {
            if(process_locals(statement)) {
                return 1;
            }
        }
    }
    return 0;
}

int FsmLocalTypes::process_locals(const AST::Node::Ptr &node)
{
    if(!node) {
        return 0;
    }
    if(node->is_node_type(AST::NodeType::Var)) {
        return process_declaration(AST::cast_to<AST::Declaration>(node));
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        if(process_locals(child)) {
            return 1;
        }
    }
    return 0;
}

AST::Declaration::Ptr FsmLocalTypes::local_read(const AST::Node::Ptr &node) const
{
    if(!node || !node->is_node_type(AST::NodeType::Identifier) ||
       AST::cast_to<AST::Identifier>(node)->get_hier()) {
        return nullptr;
    }
    const auto local = m_locals.find(AST::cast_to<AST::Identifier>(node)->get_name());
    return local == m_locals.end() ? nullptr : local->second;
}

void FsmLocalTypes::replace_by_width(const AST::Node::Ptr &node, const AST::Node::Ptr &parent) const
{
    if(!node) {
        return;
    }
    const bool is_select = node->is_node_type(AST::NodeType::Pointer) ||
                           node->is_node_type(AST::NodeType::Partselect) ||
                           node->is_node_category(AST::NodeType::PartselectIndexed);
    const AST::Declaration::Ptr local = local_read(is_select ? select_operand(node) : node);
    if(!local) {
        const AST::Node::ListPtr children = node->get_children();
        for(const AST::Node::Ptr &child : *children) {
            replace_by_width(child, node);
        }
        return;
    }
    if(local->get_unpacked_dims() && !local->get_unpacked_dims()->empty()) {
        return;
    }
    const AST::DataType::Ptr type = local->get_type();
    mpz_class width = 1;
    if(!is_select) {
        std::uint64_t declared = 0;
        bool is_signed = false;
        if(!UnbasedUnsized::type_width(type, declared, is_signed)) {
            return;
        }
        width = Misc::Math::u64_to_mpz(declared);
    } else if(type && type->get_packed_dims() && type->get_packed_dims()->size() > 1) {
        return; // a select of packed elements
    } else if(node->is_node_type(AST::NodeType::Partselect)) {
        const auto &part = AST::cast_to<AST::Partselect>(node);
        mpz_class msb;
        mpz_class lsb;
        if(!ExpressionEvaluation().evaluate_node(part->get_msb(), msb) ||
           !ExpressionEvaluation().evaluate_node(part->get_lsb(), lsb)) {
            return;
        }
        width = (msb > lsb ? msb - lsb : lsb - msb) + 1;
    } else if(!node->is_node_type(AST::NodeType::Pointer) &&
              !ExpressionEvaluation().evaluate_node(
                  AST::cast_to<AST::PartselectIndexed>(node)->get_size(), width)) {
        return;
    }
    if(width <= 0 || width > mpz_class(INT32_MAX)) {
        return;
    }
    parent->replace(node, std::make_shared<AST::IntConstN>(10, width.convert_to<int>(), false,
                                                           mpz_class(0), node->get_filename(),
                                                           node->get_line()));
}

int FsmLocalTypes::process_declaration(const AST::Declaration::Ptr &declaration)
{
    const std::string &name = declaration->get_name();
    int ret = 0;
    if(declaration->get_type() &&
       declaration->get_type()->is_node_type(AST::NodeType::TypeOpExpr)) {
        // `type(a)` is the declared type of `a` (§6.23).
        const AST::Declaration::Ptr local =
            local_read(AST::cast_to<AST::TypeOpExpr>(declaration->get_type())->get_expr());
        if(local && local->get_type() &&
           (!local->get_unpacked_dims() || local->get_unpacked_dims()->empty())) {
            declaration->set_type(AST::cast_to<AST::DataType>(local->get_type()->clone()));
        }
    }
    if(declaration->get_type()) {
        ret |= process_dimension(AST::to_node(declaration->get_type()), declaration, name);
    }
    if(declaration->get_unpacked_dims()) {
        for(const auto &dimension : *declaration->get_unpacked_dims()) {
            ret |= process_dimension(AST::to_node(dimension), declaration, name);
        }
    }
    m_locals[name] = declaration;
    return ret;
}

AST::Node::Ptr FsmLocalTypes::size_of(const AST::SystemCall::Ptr &query,
                                      const AST::Declaration::Ptr &local)
{
    const AST::DataType::Ptr type = local->get_type();
    if(query->get_args()->size() != 1 ||
       (local->get_unpacked_dims() && !local->get_unpacked_dims()->empty())) {
        return nullptr;
    }
    const std::string &name = query->get_syscall();
    const AST::Dimension::ListPtr dims = type ? type->get_packed_dims() : nullptr;
    const std::size_t count = dims ? dims->size() : 0;
    if(name == "bits" || (name == "size" && count <= 1)) {
        return UnbasedUnsized::width_expression(type, AST::to_node(query));
    }
    // The other queries read the bounds of the leftmost dimension (§20.7).
    if(name != "left" && name != "right") {
        return nullptr;
    }
    if(count == 0) {
        std::uint64_t width = 0;
        bool is_signed = false;
        if(!UnbasedUnsized::type_width(type, width, is_signed) || width == 0) {
            return nullptr;
        }
        return std::make_shared<AST::IntConstN>(
            10, -1, true, Misc::Math::u64_to_mpz(name == "left" ? width - 1 : 0),
            query->get_filename(), query->get_line());
    }
    if(!dims->front() || !dims->front()->is_node_type(AST::NodeType::RangeDim)) {
        return nullptr;
    }
    const auto &range = AST::cast_to<AST::RangeDim>(dims->front());
    const AST::Node::Ptr bound = name == "left" ? range->get_left() : range->get_right();
    return bound ? bound->clone() : nullptr;
}

int FsmLocalTypes::process_dimension(const AST::Node::Ptr &node, const AST::Node::Ptr &parent,
                                     const std::string &name)
{
    if(!node) {
        return 0;
    }
    if(node->is_node_type(AST::NodeType::SystemCall)) {
        const auto &query = AST::cast_to<AST::SystemCall>(node);
        const auto &args = query->get_args();
        const AST::Declaration::Ptr local =
            args && !args->empty() ? local_read(args->front()) : nullptr;
        const AST::Node::Ptr size = local ? size_of(query, local) : nullptr;
        if(size) {
            parent->replace(node, size);
            return 0;
        }
        if(!local && args && query->get_syscall() == "bits") {
            const AST::Node::ListPtr operands = query->get_children();
            for(const AST::Node::Ptr &operand : *operands) {
                replace_by_width(operand, node);
            }
        }
    }
    const AST::Declaration::Ptr local = local_read(node);
    if(local) {
        LOG_ERROR_N(node) << "the type of '" << name << "' reads '" << local->get_name()
                          << "': the lowering declares '" << name << "' in the module, where '"
                          << local->get_name()
                          << "' has no declaration. Only $bits, $size, $left and $right of it, "
                          << "over a packed type, are known there";
        return 1;
    }
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        if(process_dimension(child, node, name)) {
            return 1;
        }
    }
    return 0;
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
