// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/fsm_assertion_lowering.hpp>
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

/// Whether an action does more than print. A `<=` counts: a synthesizer may
/// leave an assertion out with its actions, and the commit with them.
bool does_more_than_print(const AST::Node::Ptr &node)
{
    if(!node) {
        return false;
    }
    switch(node->get_node_type()) {
    case AST::NodeType::NonblockingSubstitution:
    case AST::NodeType::EventStatement:
    case AST::NodeType::Break:
    case AST::NodeType::Continue:
    case AST::NodeType::Return:
    case AST::NodeType::BlockingSubstitution:
    case AST::NodeType::Call:
    case AST::NodeType::TaskCall:
    case AST::NodeType::ForStatement:
    case AST::NodeType::WhileStatement:
    case AST::NodeType::DoWhileStatement:
    case AST::NodeType::RepeatStatement:
    case AST::NodeType::ForeverStatement:
        return true;
    default:
        break;
    }
    const auto &children = node->get_children();
    for(const auto &child : *children) {
        if(does_more_than_print(child)) {
            return true;
        }
    }
    return false;
}

AST::Node::Ptr lowered(const AST::ImmediateAssertion::Ptr &assertion)
{
    const std::string &fn = assertion->get_filename();
    const int ln = assertion->get_line();
    const bool cover = assertion->is_node_type(AST::NodeType::ImmediateCover);

    AST::Node::Ptr fail = assertion->get_fail_statement();
    if(!fail && !cover) {
        auto text = std::make_shared<AST::StringConst>(fn, ln);
        text->set_value("Assertion failed");
        auto args = std::make_shared<AST::Node::List>();
        args->push_back(AST::to_node(text));
        auto error = std::make_shared<AST::SystemCall>(fn, ln);
        error->set_syscall("error");
        error->set_args(args);
        auto single = std::make_shared<AST::SingleStatement>(fn, ln);
        single->set_statement(AST::to_node(error));
        fail = AST::to_node(single);
    }

    auto branch = std::make_shared<AST::IfStatement>(fn, ln);
    branch->set_cond(assertion->get_cond());
    branch->set_true_statement(assertion->get_pass_statement());
    branch->set_false_statement(fail);
    if(!cover) {
        return AST::to_node(branch);
    }
    auto point = std::make_shared<AST::ImmediateCover>(fn, ln);
    point->set_deferral(assertion->get_deferral());
    point->set_cond(assertion->get_cond()->clone());
    auto statements = std::make_shared<AST::Node::List>();
    statements->push_back(AST::to_node(point));
    statements->push_back(AST::to_node(branch));
    return AST::to_node(std::make_shared<AST::Block>(statements, "", fn, ln));
}

} // namespace

int FsmAssertionLowering::process(AST::Node::Ptr node, AST::Node::Ptr parent)
{
    (void)parent;
    if(!node) {
        return 0;
    }
    if(!node->is_node_type(AST::NodeType::Module)) {
        return recurse_in_childs(node);
    }
    const auto &module = AST::cast_to<AST::Module>(node);
    const auto &marked = collect_marked(module);
    if(marked.empty()) {
        return 0;
    }
    std::map<std::string, AST::Task::Ptr> tasks;
    const auto &task_nodes = Analysis::Module::get_task_nodes(node);
    if(task_nodes) {
        for(const auto &task : *task_nodes) {
            tasks[task->get_name()] = task;
        }
    }
    std::set<const AST::Node *> marked_items;
    std::set<std::string> inside;
    int ret = 0;
    for(const auto &pair : marked) {
        ret |= lower(pair.second);
        marked_items.insert(pair.first.get());
        const auto &reached = reached_tasks(pair.second, tasks);
        inside.insert(reached.begin(), reached.end());
    }
    // A task that the rest of the module calls too stays in the output: its
    // assertions are left as they are.
    std::set<std::string> outside;
    const auto &items = module->get_items();
    if(items) {
        for(const auto &item : *items) {
            if(!item || marked_items.count(item.get()) || item->is_node_type(AST::NodeType::Task) ||
               item->is_node_type(AST::NodeType::Function)) {
                continue;
            }
            const auto &reached = reached_tasks(item, tasks);
            outside.insert(reached.begin(), reached.end());
        }
    }
    for(const auto &name : inside) {
        if(!outside.count(name)) {
            ret |= lower(AST::to_node(tasks.at(name)));
        }
    }
    return ret;
}

int FsmAssertionLowering::lower(const AST::Node::Ptr &node)
{
    if(!node) {
        return 0;
    }
    int ret = 0;
    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        // The actions first: an assertion may stand in one of another.
        ret |= lower(child);
        if(!child || !child->is_node_category(AST::NodeType::ImmediateAssertion)) {
            continue;
        }
        const auto &assertion = AST::cast_to<AST::ImmediateAssertion>(child);
        if(assertion->get_deferral() != AST::ImmediateAssertion::DeferralEnum::NONE ||
           !(does_more_than_print(assertion->get_pass_statement()) ||
             does_more_than_print(assertion->get_fail_statement()))) {
            continue;
        }
        // The condition of an assertion is read once, where it stands; the
        // one of an `if` is copied by the walk, and has to read the same
        // each time.
        if(const auto &call = find_impure_call(assertion->get_cond(), false)) {
            LOG_ERROR_N(child) << "an assertion whose action does more than print, and whose "
                               << "condition calls '$"
                               << AST::cast_to<AST::SystemCall>(call)->get_syscall()
                               << "': the action is lowered as an 'if', whose condition may "
                               << "not call it — keep an action that prints, or take the call "
                               << "out of the condition";
            ret = 1;
            continue;
        }
        node->replace(child, lowered(assertion));
    }
    return ret;
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
