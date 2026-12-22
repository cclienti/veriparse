// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/logger/file_report.hpp>
#include <veriparse/logger/logger.hpp>

#include <gtest/gtest.h>

using Veriparse::Logger::get_class_name;

// The tag of a log record is the class of the function that logs it, the
// innermost namespace for a free function in one, and the function's own
// name for a free function outside any.
TEST(MiscLogger, ClassNameOfMember)
{
    EXPECT_EQ(get_class_name("int Veriparse::Parser::VerilogDriver::parse(std::istream&)"),
              "VerilogDriver");
    EXPECT_EQ(get_class_name("void Veriparse::Parser::PreprocessorScanner::emit(const char*)"),
              "PreprocessorScanner");
}

TEST(MiscLogger, ClassNameOfFreeFunction)
{
    EXPECT_EQ(get_class_name("int veriflat(int, char**)"), "veriflat");
    EXPECT_EQ(get_class_name("int main(int, char**)"), "main");
}

// An anonymous namespace is no class: a free function in one is tagged with
// its own name, or with the named namespace around it, as GCC and Clang
// spell it.
TEST(MiscLogger, ClassNameInAnonymousNamespace)
{
    EXPECT_EQ(get_class_name("void {anonymous}::report(const string&, const std::error_code&)"),
              "report");
    EXPECT_EQ(get_class_name("void (anonymous namespace)::report(const std::string &, "
                             "const std::error_code &)"),
              "report");
    EXPECT_EQ(get_class_name("bool Veriparse::Passes::{anonymous}::helper(int)"), "Passes");
}

// A lambda is tagged as the function that holds it: its own argument list
// follows that function's, as GCC ("::<lambda(...)>") and Clang
// ("::(anonymous class)::operator()(...) const") spell it.
TEST(MiscLogger, ClassNameInLambda)
{
    EXPECT_EQ(get_class_name("bool Veriparse::Passes::ImplicitFsmElaboration::check(const "
                             "Veriparse::AST::Node::Ptr&)::<lambda(const "
                             "Veriparse::AST::Node::Ptr&)>"),
              "ImplicitFsmElaboration");
    EXPECT_EQ(get_class_name("int Veriparse::Passes::FsmEmission::emit(const "
                             "std::vector<Transition>&)::<lambda(const std::string&, size_t)>"),
              "FsmEmission");
    EXPECT_EQ(get_class_name("auto Veriparse::Passes::FsmEmission::emit(const "
                             "std::vector<Transition> &)::(anonymous class)::operator()(const "
                             "std::string &, size_t) const"),
              "FsmEmission");
    EXPECT_EQ(get_class_name("void {anonymous}::report(int)::<lambda(const string&)>"), "report");
    // Outside any function, the scope that holds the lambda is the tag.
    EXPECT_EQ(get_class_name("Veriparse::Passes::<lambda(const std::string&)>"), "Passes");
    EXPECT_EQ(get_class_name("auto Veriparse::Passes::(anonymous class)::operator()(const "
                             "std::string &) const"),
              "Passes");
}

// A template argument or a return type may hold parentheses, and an
// operator function has one in its name.
TEST(MiscLogger, ClassNameWithParenthesesBeforeTheArguments)
{
    EXPECT_EQ(get_class_name("std::function<void(int)> Veriparse::Passes::Walker::visitor(int)"),
              "Walker");
    EXPECT_EQ(get_class_name("bool Veriparse::Passes::Order::operator()(int, int) const"), "Order");
    EXPECT_EQ(get_class_name("bool Veriparse::Passes::Order::operator<(const Order&) const"),
              "Order");
    EXPECT_EQ(get_class_name("void Veriparse::Passes::Walker::run(T) [with T = int]"), "Walker");
    EXPECT_EQ(get_class_name("decltype(auto) Veriparse::Passes::Walker::get(int)"), "Walker");
}

// A source that cannot be read keeps its error and location; only the
// excerpt is missing. A text in memory may have no name either.
TEST(MiscLogger, FileReportWithoutFile)
{
    using Veriparse::Logger::file_report;
    EXPECT_EQ(file_report("syntax error", "--param-map", 1, 1, 3, 4),
              "in file \"--param-map\", line 1: syntax error");
    EXPECT_EQ(file_report("syntax error", "", 2, 3, 1, 1), "line 2 to 3: syntax error");
}
