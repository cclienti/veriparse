// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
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
