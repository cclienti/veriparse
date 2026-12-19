// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include "../../helpers/helpers.hpp"
#include "veriparse/passes/analysis/function.hpp"

#include <veriparse/passes/transformations/function_evaluation.hpp>
#include <veriparse/generators/verilog_generator.hpp>
#include <veriparse/passes/analysis/module.hpp>
#include <veriparse/parser/verilog.hpp>
#include <veriparse/importers/yaml_importer.hpp>
#include <veriparse/AST/nodes.hpp>
#include <veriparse/logger/logger.hpp>

#include <gtest/gtest.h>

#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace Veriparse;

static TestHelpers test_helpers("lib/test/passes/transformations/testcases/");

#define TEST_CORE_BODY(SVMODE)                                                                     \
    ENABLE_LOGGER;                                                                                 \
                                                                                                   \
    /* Parse the file to transform */                                                              \
    Parser::Verilog verilog;                                                                       \
    verilog.set_sv_mode(SVMODE);                                                                   \
    verilog.parse(test_helpers.get_verilog_filename(test_name));                                   \
    AST::Node::Ptr source = verilog.get_source();                                                  \
    ASSERT_TRUE(source != nullptr);                                                                \
                                                                                                   \
    /* Render existing module */                                                                   \
    test_helpers.render_node_to_dot_file(source, test_string + "_before.dot");                     \
    Passes::Analysis::Module::ModulesMap modules_map;                                              \
    Passes::Analysis::Module::get_module_dictionary(source, modules_map);                          \
                                                                                                   \
    /* List function calls */                                                                      \
    AST::FunctionCall::ListPtr functioncalls =                                                     \
        Passes::Analysis::Module::get_functioncall_nodes(modules_map[test_name]);                  \
    ASSERT_TRUE(functioncalls->size() == 1);                                                       \
    const auto &functioncall = functioncalls->front();                                             \
                                                                                                   \
    /* Get the map of function definitions */                                                      \
    Passes::Analysis::Module::FunctionMap function_map;                                            \
    Passes::Analysis::Module::get_function_dictionary(modules_map[test_name], function_map);       \
                                                                                                   \
    /* Process the function call */                                                                \
    Passes::Transformations::FunctionEvaluation::set_max_recurse(16);                              \
    Passes::Transformations::FunctionEvaluation::reset_force_automatic();                          \
    Passes::Transformations::FunctionEvaluation function_eval;                                     \
    const auto &node_result = function_eval.evaluate(functioncall, function_map);                  \
    ASSERT_TRUE(node_result != nullptr);                                                           \
    ASSERT_AST_IS_TREE(node_result); /* evaluated result must be a proper tree */                  \
                                                                                                   \
    test_helpers.render_node_to_dot_file(node_result, test_string + ".dot");                       \
    test_helpers.render_node_to_yaml_file(node_result, test_string + ".yaml");                     \
    test_helpers.render_node_to_verilog_file(node_result, test_string + ".v");                     \
                                                                                                   \
    /* load the ref and check */                                                                   \
    std::string test_ref_suffix = "refs/function_evaluation_";                                     \
    const std::string ref_filename = test_ref_suffix + test_name;                                  \
    AST::Node::Ptr node_ref =                                                                      \
        Importers::YAMLImporter().import(test_helpers.get_yaml_filename(ref_filename).c_str());    \
    ASSERT_TRUE(node_ref != nullptr);                                                              \
    ASSERT_TRUE(node_ref->is_equal(*node_result, false))

#define TEST_CORE TEST_CORE_BODY(false)
#define TEST_CORE_SV TEST_CORE_BODY(true)

/* A call the evaluator must refuse to fold (returns nullptr) — e.g. a function
 * whose result depends on a data-dependent return the interpreter cannot resolve. */
#define TEST_NOFOLD_SV                                                                             \
    ENABLE_LOGGER;                                                                                 \
    Parser::Verilog verilog;                                                                       \
    verilog.set_sv_mode(true);                                                                     \
    verilog.parse(test_helpers.get_verilog_filename(test_name));                                   \
    AST::Node::Ptr source = verilog.get_source();                                                  \
    ASSERT_TRUE(source != nullptr);                                                                \
    Passes::Analysis::Module::ModulesMap modules_map;                                              \
    Passes::Analysis::Module::get_module_dictionary(source, modules_map);                          \
    AST::FunctionCall::ListPtr functioncalls =                                                     \
        Passes::Analysis::Module::get_functioncall_nodes(modules_map[test_name]);                  \
    ASSERT_TRUE(functioncalls->size() == 1);                                                       \
    Passes::Analysis::Module::FunctionMap function_map;                                            \
    Passes::Analysis::Module::get_function_dictionary(modules_map[test_name], function_map);       \
    Passes::Transformations::FunctionEvaluation::set_max_recurse(16);                              \
    Passes::Transformations::FunctionEvaluation::reset_force_automatic();                          \
    Passes::Transformations::FunctionEvaluation function_eval;                                     \
    ASSERT_TRUE(function_eval.evaluate(functioncalls->front(), function_map) == nullptr)

TEST(PassesTransformation_FunctionEvaluation, function2) { TEST_CORE; }
TEST(PassesTransformation_FunctionEvaluation, function3) { TEST_CORE; }
TEST(PassesTransformation_FunctionEvaluation, function4) { TEST_CORE; }
// A constant function that returns via `return expr;` (§12.8) — the interpreter
// treats it as the result and early-exits.
// A defaulted trailing argument omitted at the call takes its default
// (IEEE 1800-2017 §13.5.3): f(1) with b = 3 folds to 4.
TEST(PassesTransformation_FunctionEvaluation, function_dflt0) { TEST_CORE_SV; }
TEST(PassesTransformation_FunctionEvaluation, function_return0) { TEST_CORE_SV; }
// Early `return` unwinds: g(-3) takes `return 0;` and must NOT fall through to the
// later `return x*2;` (which would give -6). Verifies statements after a jump are
// not executed.
TEST(PassesTransformation_FunctionEvaluation, function_return1) { TEST_CORE_SV; }
// `break` at a statically-resolved condition ends the interpreted loop: f(3) sums
// 0+1+2+3 = 6 then breaks (§12.8).
TEST(PassesTransformation_FunctionEvaluation, function_break0) { TEST_CORE_SV; }
// `continue` skips the rest of one iteration: f(5) counts 0,1,3,4 = 4 (skips i==2).
TEST(PassesTransformation_FunctionEvaluation, function_continue0) { TEST_CORE_SV; }
// A data-dependent `return` (guard reads a non-argument signal) cannot be resolved,
// so the call must NOT be folded to a constant that ignores that exit (§12.8).
TEST(PassesTransformation_FunctionEvaluation, function_condret0) { TEST_NOFOLD_SV; }
// Same, with the data-dependent return *inside a loop*: the exit must not be
// missed just because the loop body is where it hides (ADR-0005 §3.1.1).
TEST(PassesTransformation_FunctionEvaluation, function_condret1) { TEST_NOFOLD_SV; }

namespace
{

// The value of the last call written in the module @p text holds, as
// Verilog; empty when the call is not evaluated.
std::string folded(const std::string &text, bool sv_mode = false, std::int64_t max_depth = 1 << 16)
{
    Parser::Verilog verilog;
    verilog.set_sv_mode(sv_mode);
    std::istringstream iss(text);
    if(verilog.parse(iss) || !verilog.get_source()) {
        return "parse error";
    }
    Passes::Analysis::Module::ModulesMap modules_map;
    Passes::Analysis::Module::get_module_dictionary(verilog.get_source(), modules_map);
    const auto &module = modules_map.begin()->second;
    const auto calls = Passes::Analysis::Module::get_functioncall_nodes(module);
    Passes::Analysis::Module::FunctionMap function_map;
    Passes::Analysis::Module::get_function_dictionary(module, function_map);
    Passes::Transformations::FunctionEvaluation::set_max_recurse(max_depth);
    Passes::Transformations::FunctionEvaluation::reset_force_automatic();
    const auto result =
        Passes::Transformations::FunctionEvaluation().evaluate(calls->back(), function_map);
    return result ? Generators::VerilogGenerator().render(result) : std::string();
}

std::string in_module(const std::string &function, const std::string &call)
{
    return "module t;\n" + function + "\n  localparam P = " + call + ";\nendmodule\n";
}

} // namespace

// A constant function need not be automatic (IEEE 1364-2005 §10.4.5, IEEE
// 1800-2017 §13.4.3): a static one with variables of its own is evaluated
// when it writes each of them before reading it.
TEST(PassesTransformation_FunctionEvaluation, static_function_with_variables)
{
    ENABLE_LOGGER;
    EXPECT_EQ(folded(in_module("  function integer clog2;\n"
                               "    input integer v;\n"
                               "    integer i;\n"
                               "    begin\n"
                               "      clog2 = 0;\n"
                               "      for (i = v - 1; i > 0; i = i >> 1) clog2 = clog2 + 1;\n"
                               "    end\n"
                               "  endfunction",
                               "clog2(9)")),
              "4");
    EXPECT_EQ(folded(in_module("  function [7:0] sq(input [7:0] i);\n"
                               "    reg [15:0] temp;\n"
                               "    begin temp = i * i; sq = temp[7:0]; end\n"
                               "  endfunction",
                               "sq(8'd7)")),
              "8'd49");
}

// A static function whose result depends on what an earlier call left is
// not evaluated: a variable read before it is written has no value.
TEST(PassesTransformation_FunctionEvaluation, static_function_keeping_a_value)
{
    ENABLE_LOGGER;
    // A variable read before it is written.
    EXPECT_EQ(folded(in_module("  function integer acc(input integer v);\n"
                               "    integer t;\n"
                               "    begin t = t + v; acc = t; end\n"
                               "  endfunction",
                               "acc(2)")),
              "");
    // A variable written on the other branch only.
    EXPECT_EQ(folded(in_module("  function integer half(input integer v);\n"
                               "    integer t;\n"
                               "    begin if (v > 3) t = 1; half = t; end\n"
                               "  endfunction",
                               "half(2)")),
              "");
    // The result written on the other branch only.
    EXPECT_EQ(folded(in_module("  function integer part(input integer v);\n"
                               "    begin if (v > 3) part = 1; end\n"
                               "  endfunction",
                               "part(2)")),
              "");
    // A variable that starts from a value given once.
    EXPECT_EQ(folded(in_module("  function integer init(input integer v);\n"
                               "    integer t = 1;\n"
                               "    begin t = t + v; init = t; end\n"
                               "  endfunction",
                               "init(2)"),
                     true),
              "");
    // The same function, automatic, starts from that value at each call.
    EXPECT_EQ(folded(in_module("  function automatic integer init(input integer v);\n"
                               "    integer t = 1;\n"
                               "    begin t = t + v; init = t; end\n"
                               "  endfunction",
                               "init(2)"),
                     true),
              "3");
}

// The conditional operator evaluates the operand it selects only (IEEE
// 1800-2017 §11.4.11): the call in the other one, which would not end, is
// not made.
TEST(PassesTransformation_FunctionEvaluation, conditional_recursion)
{
    ENABLE_LOGGER;
    const std::string lg = "  function automatic integer lg(input integer v);\n"
                           "    begin lg = (v <= 1) ? 0 : 1 + lg(v >> 1); end\n"
                           "  endfunction";
    EXPECT_EQ(folded(in_module(lg, "lg(1000)")), "9");
    // The selected operand is the second one.
    EXPECT_EQ(folded(in_module("  function automatic integer lg(input integer v);\n"
                               "    begin lg = (v > 1) ? 1 + lg(v >> 1) : 0; end\n"
                               "  endfunction",
                               "lg(1000)")),
              "9");
    // A sized result.
    EXPECT_EQ(folded(in_module("  function automatic [7:0] lg(input [7:0] v);\n"
                               "    begin lg = (v <= 1) ? 8'd0 : 8'd1 + lg(v >> 1); end\n"
                               "  endfunction",
                               "lg(8'd200)")),
              "8'd7");
    // A static function that calls itself shares its variables between
    // the calls (§13.4.2): it is not evaluated.
    EXPECT_EQ(folded(in_module("  function integer lg(input integer v);\n"
                               "    begin lg = (v <= 1) ? 0 : 1 + lg(v >> 1); end\n"
                               "  endfunction",
                               "lg(16)")),
              "");
}

// An unbased unsized literal in the operand that is not selected gives the
// result its type, as any operand does (IEEE 1800-2017 §5.7.1, §11.4.11):
// the call in the other one is not made, and the recursion ends.
TEST(PassesTransformation_FunctionEvaluation, conditional_recursion_unbased_unsized)
{
    ENABLE_LOGGER;
    EXPECT_EQ(folded(in_module("  function automatic int f(input int x);\n"
                               "    return x ? 1 + f(x - 1) : '0;\n"
                               "  endfunction",
                               "f(3)"),
                     true, 64),
              "3");
    // '1 fills the 32 bits of the unsigned result: f(0) is 32'hffffffff,
    // which the int return holds as -1.
    EXPECT_EQ(folded(in_module("  function automatic int f(input int x);\n"
                               "    return x ? 1 + f(x - 1) : '1;\n"
                               "  endfunction",
                               "f(3)"),
                     true, 64),
              "2");
    // A conditional whose condition is the literal, in the operand not
    // selected: its type is known without the call.
    EXPECT_EQ(folded(in_module("  function automatic int f(input int x);\n"
                               "    return x ? 1 + ('1 ? f(x - 1) : 0) : 0;\n"
                               "  endfunction",
                               "f(3)"),
                     true, 64),
              "3");
}

// An operand the evaluator cannot give a value ('x) is selected: the call in
// the other one is not made, and the call is left as written at once, not
// at the call depth limit.
TEST(PassesTransformation_FunctionEvaluation, conditional_recursion_unknown_operand)
{
    auto oss = std::make_shared<std::ostringstream>();
    Logger::remove_all_sinks();
    Logger::add_stream_sink(oss);
    const std::string result = folded(in_module("  function automatic int f(input int x);\n"
                                                "    return x ? 1 + f(x - 1) : 'x;\n"
                                                "  endfunction",
                                                "f(3)"),
                                      true, 64);
    Logger::flush();
    Logger::remove_all_sinks();
    EXPECT_EQ(result, "");
    EXPECT_EQ(oss->str().find("calls deep"), std::string::npos) << oss->str();
}

// A call in the operand that is not selected, to a function whose return
// type the evaluator does not size, is still made when it ends: the result
// takes its width from it.
TEST(PassesTransformation_FunctionEvaluation, conditional_unselected_named_type)
{
    ENABLE_LOGGER;
    const std::string g = "  typedef logic [7:0] b_t;\n"
                          "  function automatic b_t g(input int x);\n"
                          "    return 8'(x);\n"
                          "  endfunction\n";
    EXPECT_EQ(folded(in_module(g + "  function automatic int f(input int x);\n"
                                   "    return x ? 8'd5 : g(x);\n"
                                   "  endfunction",
                               "f(1)"),
                     true),
              "5");
    // A literal compared with such an operand takes its width.
    EXPECT_EQ(folded(in_module(g + "  function automatic int h(input int x);\n"
                                   "    return (x ? 8'd5 : g(x)) == '0;\n"
                                   "  endfunction",
                               "h(1)"),
                     true),
              "0");
}

// `&&` and `||` do not evaluate a second operand the first one makes
// useless (IEEE 1800-2017 §11.3.5, §11.4.7): the recursion ends there.
TEST(PassesTransformation_FunctionEvaluation, logical_recursion)
{
    ENABLE_LOGGER;
    const std::string pow2 = "  function automatic integer pow2(input integer v);\n"
                             "    begin pow2 = (v == 1) || (v % 2 == 0 && pow2(v / 2)); end\n"
                             "  endfunction";
    EXPECT_EQ(folded(in_module(pow2, "pow2(64)")), "1");
    EXPECT_EQ(folded(in_module(pow2, "pow2(48)")), "0");
    const std::string all = "  function automatic integer all(input integer v);\n"
                            "    begin all = (v != 0) && (v == 1 || all(v - 1)); end\n"
                            "  endfunction";
    EXPECT_EQ(folded(in_module(all, "all(5)")), "1");
    EXPECT_EQ(folded(in_module(all, "all(0)")), "0");
}

// The operand that is not selected still gives its width to the result. A
// shift count is self-determined: beside a call that returns 16 bits,
// 8'hff + 8'd1 is 256 and the 1 is shifted out; without it the sum has 8
// bits and is 0.
TEST(PassesTransformation_FunctionEvaluation, conditional_unselected_width)
{
    ENABLE_LOGGER;
    const std::string wide = "  function automatic [15:0] g(input integer v);\n"
                             "    begin g = f(v - 1); end\n"
                             "  endfunction\n";
    EXPECT_EQ(folded("module t;\n" + wide +
                     "  function automatic integer f(input integer v);\n"
                     "    begin f = 1 << ((v <= 1 ? 8'hff : g(v)) + 8'd1); end\n"
                     "  endfunction\n"
                     "  localparam P = f(1);\n"
                     "endmodule\n"),
              "0");
    EXPECT_EQ(folded("module t;\n" + wide +
                     "  function automatic integer f(input integer v);\n"
                     "    begin f = 1 << ((v <= 1 ? 8'hff : 8'd0) + 8'd1); end\n"
                     "  endfunction\n"
                     "  localparam P = f(1);\n"
                     "endmodule\n"),
              "1");
}

// A call in the operand that is not selected, under an operator that gives
// one bit: the result has the width of the other operand, as without the
// call.
TEST(PassesTransformation_FunctionEvaluation, conditional_unselected_one_bit)
{
    ENABLE_LOGGER;
    const std::string wide = "  function automatic [15:0] g(input integer v);\n"
                             "    begin g = v; end\n"
                             "  endfunction\n";
    for(const std::string unselected : {"(g(1) > 0)", "!g(1)", "(g(1) && 1)", "|g(1)"}) {
        EXPECT_EQ(folded("module t;\n" + wide +
                         "  function automatic integer f(input integer v);\n"
                         "    begin f = 1 << ((v <= 1 ? 8'hff : " +
                         unselected +
                         ") + 8'd1); end\n"
                         "  endfunction\n"
                         "  localparam P = f(1);\n"
                         "endmodule\n"),
                  "1")
            << unselected;
    }
}

// Nested calls stop at the count asked for, or at the stack they may use,
// and the calls around the deepest one have no result either.
TEST(PassesTransformation_FunctionEvaluation, call_depth)
{
    ENABLE_LOGGER;
    using Passes::Transformations::FunctionEvaluation;
    const std::string deep = "  function automatic integer deep(input integer v);\n"
                             "    begin deep = (v == 0) ? 0 : 1 + deep(v - 1); end\n"
                             "  endfunction";
    EXPECT_EQ(folded(in_module(deep, "deep(10)"), false, 16), "10");
    EXPECT_EQ(folded(in_module(deep, "deep(100)"), false, 16), "");
    EXPECT_EQ(folded(in_module(deep, "deep(300)")), "300");
    // More calls than the stack of the program holds.
    EXPECT_EQ(folded(in_module(deep, "deep(60000)")), "");

    // With little stack allowed, the same recursion stops sooner, and a
    // body that nests statements and expressions sooner still.
    FunctionEvaluation::set_max_stack(64 << 10);
    EXPECT_EQ(folded(in_module(deep, "deep(300)")), "");
    FunctionEvaluation::set_max_stack(0);

    // A function that calls itself twice without an end is refused once:
    // the calls around the deepest one make no other.
    EXPECT_EQ(folded(in_module("  function automatic integer twice(input integer v);\n"
                               "    integer a;\n"
                               "    begin a = twice(v + 1); twice = a + twice(v + 1); end\n"
                               "  endfunction",
                               "twice(0)")),
              "");
}

// A function asked to be evaluated as an automatic one is, when it calls
// itself too.
TEST(PassesTransformation_FunctionEvaluation, forced_automatic_recursion)
{
    ENABLE_LOGGER;
    Parser::Verilog verilog;
    std::istringstream iss("module t;\n"
                           "  function integer fact(input integer n);\n"
                           "    begin fact = (n <= 1) ? 1 : n * fact(n - 1); end\n"
                           "  endfunction\n"
                           "  localparam P = fact(5);\n"
                           "endmodule\n");
    ASSERT_EQ(verilog.parse(iss), 0);
    Passes::Analysis::Module::ModulesMap modules_map;
    Passes::Analysis::Module::get_module_dictionary(verilog.get_source(), modules_map);
    const auto &module = modules_map.begin()->second;
    const auto calls = Passes::Analysis::Module::get_functioncall_nodes(module);
    Passes::Analysis::Module::FunctionMap function_map;
    Passes::Analysis::Module::get_function_dictionary(module, function_map);
    Passes::Transformations::FunctionEvaluation::set_max_recurse(1 << 16);
    Passes::Transformations::FunctionEvaluation::set_force_automatic();
    const auto result =
        Passes::Transformations::FunctionEvaluation().evaluate(calls->back(), function_map);
    Passes::Transformations::FunctionEvaluation::reset_force_automatic();
    ASSERT_NE(result, nullptr);
    EXPECT_EQ(Generators::VerilogGenerator().render(result), "120");
}

// A local of an inner block holds no more than its width, as one of the
// outermost block does: 8'd194 ^ 30 is 220, and 12 in four bits.
TEST(PassesTransformation_FunctionEvaluation, narrow_local_of_an_inner_block)
{
    ENABLE_LOGGER;
    EXPECT_EQ(folded("module t;\n"
                     "  function automatic integer f(input integer v);\n"
                     "    begin f = 0; if (v == 1) begin reg [3:0] k;\n"
                     "      k = 8'd194 ^ 30; f = k + 1; end end\n"
                     "  endfunction\n"
                     "  localparam P = f(1);\n"
                     "endmodule\n"),
              "13");
}

// A local whose width is a size query of an argument or of another local
// holds no more than that width (IEEE 1800-2017 §20.6.2, §20.7): 37 is 5 in
// four bits, whichever query gives them.
TEST(PassesTransformation_FunctionEvaluation, local_sized_by_a_query)
{
    ENABLE_LOGGER;
    const std::vector<std::string> types = {
        "logic [$bits(P)-1:0] t;",
        "logic [$size(P)-1:0] t;",
        "logic [$left(P):$right(P)] t;",
        "logic [3:0] u; logic [$bits(u)-1:0] t;",
    };
    for(const std::string &type : types) {
        EXPECT_EQ(folded(in_module("  function automatic logic [7:0] f(input logic [3:0] P,\n"
                                   "                                   input logic [7:0] x);\n"
                                   "    " +
                                       type +
                                       "\n"
                                       "    t = 37; return x ^ t;\n"
                                       "  endfunction",
                                   "f(1, 0)"),
                         true),
                  "8'd5")
            << type;
    }
}

// A width that does not evaluate in the function leaves the call as written:
// the value cannot be held at it.
TEST(PassesTransformation_FunctionEvaluation, local_of_unknown_width)
{
    ENABLE_LOGGER;
    EXPECT_EQ(folded("module t;\n"
                     "  logic [3:0] a;\n"
                     "  function automatic logic [7:0] f(input logic [7:0] x);\n"
                     "    logic [$bits(a)-1:0] t;\n"
                     "    t = 37; return x ^ t;\n"
                     "  endfunction\n"
                     "  localparam P = f(0);\n"
                     "endmodule\n",
                     true),
              "");
}
