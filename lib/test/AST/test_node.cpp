// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <gtest/gtest.h>
#include <veriparse/AST/nodes.hpp>
#include <veriparse/logger/logger.hpp>

using namespace Veriparse;

TEST(NodeTest, ConstructorTest)
{
    Logger::remove_all_sinks();
    Logger::add_text_sink("NodeTest.ConstructorTest.log");
    Logger::add_stderr_sink();

    AST::WireNet wire1;
    AST::WireNet wire2("test", 5);

    ASSERT_EQ(AST::NodeType::WireNet, wire1.get_node_type());
    ASSERT_TRUE(wire1.is_node_type(AST::NodeType::WireNet));
    ASSERT_TRUE(wire1.is_node_category(AST::NodeType::Node));
    ASSERT_TRUE(wire1.is_node_category(AST::NodeType::Net));
    ASSERT_TRUE(wire1.is_node_category(AST::NodeType::Declaration));
    ASSERT_EQ(std::string(""), wire1.get_filename());
    ASSERT_EQ(0, wire1.get_line());

    ASSERT_EQ(AST::NodeType::WireNet, wire2.get_node_type());
    ASSERT_TRUE(wire2.is_node_type(AST::NodeType::WireNet));
    ASSERT_TRUE(wire2.is_node_category(AST::NodeType::Node));
    ASSERT_TRUE(wire2.is_node_category(AST::NodeType::Net));
    ASSERT_TRUE(wire2.is_node_category(AST::NodeType::Declaration));
    ASSERT_EQ(std::string("test"), wire2.get_filename());
    ASSERT_EQ(5, wire2.get_line());
}

TEST(NodeTest, OperatorEqualOrNot)
{
    Logger::remove_all_sinks();
    Logger::add_text_sink("NodeTest.OperatorEqualOrNot.log");
    Logger::add_stderr_sink();

    AST::Var node1;
    node1.set_name("reg");
    AST::Var node2;
    node2.set_name("reg");

    ASSERT_TRUE(node1 == node2);
    ASSERT_TRUE(node1.is_equal(node2));
    ASSERT_FALSE(node1 != node2);
    ASSERT_FALSE(node1.is_not_equal(node2));
}

// The children of a node are compared with what they are to it: the same
// statement in the other arm of an if, or the same items shared out
// differently between two lists, is another node.
TEST(NodeTest, EqualChildrenInOtherMembers)
{
    Logger::remove_all_sinks();
    Logger::add_text_sink("NodeTest.EqualChildrenInOtherMembers.log");
    Logger::add_stderr_sink();

    const auto name_of = [](const std::string &name) {
        auto id = std::make_shared<AST::Identifier>("test", 1);
        id->set_name(name);
        return AST::to_node(id);
    };

    AST::IfStatement on_true, on_false, same;
    for(AST::IfStatement *node : {&on_true, &on_false, &same}) {
        node->set_cond(name_of("c"));
    }
    on_true.set_true_statement(name_of("s"));
    on_false.set_false_statement(name_of("s"));
    same.set_true_statement(name_of("s"));
    ASSERT_TRUE(on_true.is_equal(same));
    ASSERT_FALSE(on_true.is_equal(on_false));
    ASSERT_TRUE(on_true.is_not_equal(on_false));

    const auto list_of = [&](const std::vector<std::string> &names) {
        auto list = std::make_shared<AST::Node::List>();
        for(const auto &name : names) {
            list->push_back(name_of(name));
        }
        return list;
    };
    AST::Case one_label, two_labels;
    one_label.set_cond(list_of({"a"}));
    one_label.set_statement(name_of("b"));
    two_labels.set_cond(list_of({"a", "b"}));
    ASSERT_FALSE(one_label.is_equal(two_labels));
}
