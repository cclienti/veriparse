// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include "../../helpers/helpers.hpp"

#include <veriparse/passes/analysis/module.hpp>
#include <veriparse/passes/analysis/function.hpp>
#include <veriparse/parser/verilog.hpp>
#include <veriparse/logger/logger.hpp>

#include <gtest/gtest.h>

#include <sstream>
#include <string>

using namespace Veriparse;
using namespace Passes;

static TestHelpers test_helpers("lib/test/parser/testcases/");

TEST(PassesAnalysis_Function, function0)
{
    ENABLE_LOGGER;

    Parser::Verilog verilog;
    verilog.parse(test_helpers.get_verilog_filename(test_name));
    const auto &source = verilog.get_source();
    ASSERT_NE(source, nullptr);

    const auto &functions = Analysis::Module::get_function_nodes(source);
    ASSERT_NE(functions, nullptr);
    ASSERT_EQ(functions->size(), 1);

    ASSERT_TRUE(Analysis::Function::is_like_automatic(functions->front()));
}

TEST(PassesAnalysis_Function, function1)
{
    ENABLE_LOGGER;

    Parser::Verilog verilog;
    verilog.parse(test_helpers.get_verilog_filename(test_name));
    const auto &source = verilog.get_source();
    ASSERT_NE(source, nullptr);

    const auto &functions = Analysis::Module::get_function_nodes(source);
    ASSERT_NE(functions, nullptr);
    ASSERT_EQ(functions->size(), 1);

    ASSERT_TRUE(Analysis::Function::is_like_automatic(functions->front()));
}

TEST(PassesAnalysis_Function, function2)
{
    ENABLE_LOGGER;

    Parser::Verilog verilog;
    verilog.parse(test_helpers.get_verilog_filename(test_name));
    const auto &source = verilog.get_source();
    ASSERT_NE(source, nullptr);

    const auto &functions = Analysis::Module::get_function_nodes(source);
    ASSERT_NE(functions, nullptr);
    ASSERT_EQ(functions->size(), 1);

    // A static function with variables of its own: a call is evaluated when
    // it writes them before reading them.
    ASSERT_TRUE(Analysis::Function::is_like_automatic(functions->front()));
}

TEST(PassesAnalysis_Function, function3)
{
    ENABLE_LOGGER;

    Parser::Verilog verilog;
    verilog.parse(test_helpers.get_verilog_filename(test_name));
    const auto &source = verilog.get_source();
    ASSERT_NE(source, nullptr);

    const auto &functions = Analysis::Module::get_function_nodes(source);
    ASSERT_NE(functions, nullptr);
    ASSERT_EQ(functions->size(), 1);

    ASSERT_TRUE(Analysis::Function::is_like_automatic(functions->front()));
}

namespace
{

bool like_automatic(const std::string &text)
{
    Parser::Verilog verilog;
    verilog.set_sv_mode(true);
    std::istringstream iss(text);
    EXPECT_EQ(verilog.parse(iss), 0);
    const auto &functions = Analysis::Module::get_function_nodes(verilog.get_source());
    EXPECT_EQ(functions->size(), 1u);
    return Analysis::Function::is_like_automatic(functions->front());
}

} // namespace

// What makes a call of a static function depend on an earlier one, as its
// declaration shows it.
TEST(PassesAnalysis_Function, static_function_state)
{
    ENABLE_LOGGER;
    EXPECT_TRUE(like_automatic("module t;\n"
                               "  function integer f(input integer v);\n"
                               "    integer t;\n"
                               "    begin t = v; f = t; end\n"
                               "  endfunction\n"
                               "endmodule\n"));
    // A variable with an initial value.
    EXPECT_FALSE(like_automatic("module t;\n"
                                "  function integer f(input integer v);\n"
                                "    integer t = 1;\n"
                                "    begin f = t + v; end\n"
                                "  endfunction\n"
                                "endmodule\n"));
    EXPECT_TRUE(like_automatic("module t;\n"
                               "  function automatic integer f(input integer v);\n"
                               "    integer t = 1;\n"
                               "    begin f = t + v; end\n"
                               "  endfunction\n"
                               "endmodule\n"));
    // An argument that is not an input.
    EXPECT_FALSE(like_automatic("module t;\n"
                                "  function automatic integer f(input integer v, ref integer o);\n"
                                "    begin o = v; f = v; end\n"
                                "  endfunction\n"
                                "endmodule\n"));
    // A variable of the module written.
    EXPECT_FALSE(like_automatic("module t;\n"
                                "  integer seen;\n"
                                "  function automatic integer f(input integer v);\n"
                                "    begin seen = v; f = v + 1; end\n"
                                "  endfunction\n"
                                "endmodule\n"));
    // A variable written static in an automatic function.
    EXPECT_FALSE(like_automatic("module t;\n"
                                "  function automatic integer f(input integer v);\n"
                                "    static integer t = 1;\n"
                                "    begin f = t + v; end\n"
                                "  endfunction\n"
                                "endmodule\n"));
}
