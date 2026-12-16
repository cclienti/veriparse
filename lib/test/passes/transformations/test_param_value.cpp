// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include "../../helpers/helpers.hpp"

#include <veriparse/AST/nodes.hpp>
#include <veriparse/generators/verilog_generator.hpp>
#include <veriparse/logger/logger.hpp>
#include <veriparse/parser/verilog.hpp>
#include <veriparse/passes/analysis/module.hpp>
#include <veriparse/passes/transformations/resolve_module.hpp>

#include <gtest/gtest.h>

#include <memory>
#include <sstream>
#include <string>

using namespace Veriparse;

// A parameter declared with a type or a range converts the value it is
// given to that type (IEEE 1800-2017 §6.20.2, ADR-0026): the value is
// inlined with the parameter's width and sign, not as the expression was
// written.
namespace
{

struct Resolved
{
    int rc = 1;
    std::string verilog;
    std::string log;
};

Resolved resolve(const std::string &text, const std::string &top,
                 const AST::ParamArg::ListPtr &params = AST::ParamArg::ListPtr(),
                 bool fsm_elaboration = false)
{
    Resolved result;
    auto oss = std::make_shared<std::ostringstream>();
    Logger::remove_all_sinks();
    Logger::add_stream_sink(oss);

    Parser::Verilog verilog;
    verilog.set_sv_mode(true);
    std::istringstream stream(text);
    if(verilog.parse(stream) == 0 && verilog.get_source()) {
        Passes::Analysis::Module::ModulesMap modules_map;
        Passes::Analysis::Module::get_module_dictionary(verilog.get_source(), modules_map);
        if(modules_map.count(top) == 1) {
            Passes::Transformations::ResolveModule resolve_module(params, modules_map, true,
                                                                  fsm_elaboration);
            result.rc = resolve_module.run(modules_map[top]);
            result.verilog = Generators::VerilogGenerator().render(modules_map[top]);
        }
    }

    Logger::flush();
    Logger::remove_all_sinks();
    result.log = oss->str();
    return result;
}

} // namespace

// The width shows wherever it counts: a concatenation, `$bits`.
TEST(PassesTransformation_ParamValue, width_in_concat)
{
    const auto r = resolve("module top #(parameter logic [2:0] P = 5, parameter bit [1:0] B = 7)\n"
                           "           (input logic [3:0] a, output logic [7:0] o, n);\n"
                           "  assign o = {P, a, B};\n"
                           "  assign n = $bits(P);\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign o = { 3'd5, a, 2'd3 };"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("$bits(3'd5)"), std::string::npos) << r.verilog;
}

// A value wider than the type is truncated; a signed type reads the bits
// as two's complement; a range alone is unsigned.
TEST(PassesTransformation_ParamValue, truncation_and_sign)
{
    const auto r = resolve("module top #(parameter logic [2:0] P = 3'd7 + 3'd1,\n"
                           "             parameter signed [3:0] S = 4'd9,\n"
                           "             parameter [3:0] R = 20)\n"
                           "           (output logic [7:0] p, r, output logic neg);\n"
                           "  assign p = P;\n"
                           "  assign neg = S < 0;\n"
                           "  assign r = R;\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign p = 3'd0;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign neg = 1'b1;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign r = 4'd4;"), std::string::npos) << r.verilog;
}

// An instance override is converted like a default, and a localparam that
// reads a converted parameter is converted in turn.
TEST(PassesTransformation_ParamValue, override_and_dependent_localparam)
{
    auto params = std::make_shared<AST::ParamArg::List>();
    params->push_back(std::make_shared<AST::ParamArg>(
        std::make_shared<AST::IntConstN>(10, -1, false, mpz_class(13)), "P"));
    const auto r = resolve("module top #(parameter logic [2:0] P = 0)\n"
                           "           (output logic [7:0] p, q);\n"
                           "  localparam logic [4:0] Q = P + 1;\n"
                           "  assign p = P;\n"
                           "  assign q = Q;\n"
                           "endmodule\n",
                           "top", params);
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign p = 3'd5;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign q = 5'd6;"), std::string::npos) << r.verilog;
}

// `int` and `integer` are the type an unsized number already has: the
// value stays a plain number. An untyped parameter keeps its value as is.
TEST(PassesTransformation_ParamValue, int_and_untyped_stay_plain)
{
    const auto r = resolve("module top #(parameter int I = 5, parameter integer J = I * 2,\n"
                           "             parameter U = 4'd3)\n"
                           "           (output logic [31:0] i, j, output logic [7:0] u);\n"
                           "  assign i = I;\n"
                           "  assign j = J;\n"
                           "  assign u = U;\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign i = 5;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign j = 10;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign u = 4'd3;"), std::string::npos) << r.verilog;
}

// A concatenation of constants is one constant of the summed width. A
// select with a constant index folds; one with a variable index reads a
// localparam that holds the constant, under the parameter's name.
TEST(PassesTransformation_ParamValue, concat_value_and_select)
{
    const auto r = resolve("module top(input logic [2:0] i, output logic [3:0] z,\n"
                           "           output logic w, y);\n"
                           "  localparam logic [15:0] C = {8'h11, 8'h01};\n"
                           "  localparam logic [7:0] K = 8'hA5;\n"
                           "  assign z = C[8+:4];\n"
                           "  assign w = C[i];\n"
                           "  assign y = K[i];\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign z = 4'h1;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("localparam C = 16'h1101;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("localparam K = 8'ha5;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign w = C[i];"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign y = K[i];"), std::string::npos) << r.verilog;
}

// A value that folds only once a function is evaluated is cast to the
// type first, and the cast folds with it.
TEST(PassesTransformation_ParamValue, function_value)
{
    const auto r = resolve("module top(output logic [7:0] k);\n"
                           "  function automatic logic [7:0] f(input logic [7:0] x);\n"
                           "    f = x + 8'd200;\n"
                           "  endfunction\n"
                           "  localparam logic [3:0] K = f(8'd100);\n"
                           "  assign k = {K, K};\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign k = { 4'd12, 4'd12 };"), std::string::npos) << r.verilog;
}

// A parameter that is kept stays a name in the parameters that read it:
// its default is not their value. A typed one that reads it is cast, to
// the width and to the sign of its type.
TEST(PassesTransformation_ParamValue, kept_parameter)
{
    auto params = std::make_shared<AST::ParamArg::List>();
    params->push_back(std::make_shared<AST::ParamArg>(nullptr, "W"));
    const auto r = resolve("module top #(parameter W = 8, parameter B = W * 2,\n"
                           "             parameter logic [7:0] Q = W + 1)\n"
                           "           (output logic [B-1:0] y, output logic [15:0] z);\n"
                           "  assign y = '0;\n"
                           "  assign z = {Q, 8'd0};\n"
                           "endmodule\n",
                           "top", params);
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("parameter W = 8"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("output logic [W*2-1:0] y"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign z = { unsigned'(8'(W + 1)), 8'd0 };"), std::string::npos)
        << r.verilog;
}

// A parameter whose range reads a kept parameter cannot take its type here,
// and a range takes no cast: it stays declared, as a localparam, and the
// declaration converts the value. The parameters that read it keep its name.
TEST(PassesTransformation_ParamValue, kept_parameter_range)
{
    auto params = std::make_shared<AST::ParamArg::List>();
    params->push_back(std::make_shared<AST::ParamArg>(nullptr, "W"));
    const auto r = resolve("module top #(parameter W = 8, parameter [W-1:0] R = 3,\n"
                           "             parameter X = R + 1)\n"
                           "           (output wire [W:0] y, output wire [31:0] x,\n"
                           "            output wire [8:0] q);\n"
                           "  localparam [W-1:0] L = 5;\n"
                           "  localparam [7:0] Q = W + 1;\n"
                           "  assign y = {R, 1'b1} ^ {L, 1'b0};\n"
                           "  assign x = X;\n"
                           "  assign q = {Q, 1'b0};\n"
                           "endmodule\n",
                           "top", params);
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_EQ(r.log.find("without the conversion"), std::string::npos) << r.log;
    EXPECT_NE(r.verilog.find("module top #(parameter W = 8)"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("localparam [W-1:0] R = 3;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("localparam [W-1:0] L = 5;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("localparam [7:0] Q = W + 1;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign y = { R, 1'b1 } ^ { L, 1'b0 };"), std::string::npos)
        << r.verilog;
    EXPECT_NE(r.verilog.find("assign x = R + 1;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign q = { Q, 1'b0 };"), std::string::npos) << r.verilog;
}

// A constant read by a select that was not a constant yet when its
// parameter was inlined (a function call folded later) gets a generated
// name, and is declared once for the selects that read it.
TEST(PassesTransformation_ParamValue, select_constant_name)
{
    const auto r = resolve("module top(input logic [1:0] i, output logic a, b);\n"
                           "  function automatic logic [7:0] f(input logic [7:0] x);\n"
                           "    f = x + 8'd200;\n"
                           "  endfunction\n"
                           "  localparam logic [3:0] K = f(8'd100);\n"
                           "  assign a = K[i];\n"
                           "  assign b = K[~i];\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    const std::string decl = "localparam select_constant = 4'd12;";
    const auto first = r.verilog.find(decl);
    ASSERT_NE(first, std::string::npos) << r.verilog;
    EXPECT_EQ(r.verilog.find(decl, first + 1), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign a = select_constant[i];"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign b = select_constant[~i];"), std::string::npos) << r.verilog;
}

// Only a kept parameter keeps a parameter declared. One whose value reads
// a genvar, or a localparam inlined after it, is inlined as before: the
// generate conditions that read it must still resolve.
TEST(PassesTransformation_ParamValue, later_names_are_inlined)
{
    const auto r = resolve("module top(input wire [15:0] a, output wire [15:0] o,\n"
                           "           output wire [7:0] p);\n"
                           "  localparam AW = 4;\n"
                           "  parameter [3:0] INIT = AW - 1;\n"
                           "  for (genvar i = 0; i < 2; i = i + 1) begin : g\n"
                           "    localparam [3:0] SEL = i;\n"
                           "    if (SEL == 1) begin : one\n"
                           "      assign o[i*8+:8] = a[i*8+:8] + 1;\n"
                           "    end else begin : other\n"
                           "      assign o[i*8+:8] = a[i*8+:8];\n"
                           "    end\n"
                           "  end\n"
                           "  if (INIT == 3) begin : h\n"
                           "    assign p = a[7:0] + INIT;\n"
                           "  end\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_EQ(r.verilog.find("localparam"), std::string::npos) << r.verilog;
    EXPECT_EQ(r.verilog.find("if"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign o[0+:8] = a[0+:8];"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign o[8+:8] = a[8+:8] + 1;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign p = a[7:0] + 3;"), std::string::npos) << r.verilog;
}

// A size cast keeps the sign of its operand (IEEE 1800-2017 6.24.1), and
// an unsized decimal number is signed: the folded cast is signed, so the
// comparison it stands in stays a signed one.
TEST(PassesTransformation_ParamValue, size_cast_keeps_sign)
{
    const auto r = resolve("module top(input logic signed [7:0] a, output logic c, d);\n"
                           "  assign c = a < 8'(5);\n"
                           "  assign d = a < 8'(8'd5);\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign c = a < 8'sd5;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign d = a < 8'd5;"), std::string::npos) << r.verilog;
}

// An integer value becomes a real in a parameter, a variable, a formal or a
// function result declared real (IEEE 1800-2017 §6.12.1): what reads it
// divides reals.
TEST(PassesTransformation_ParamValue, integer_value_of_a_real)
{
    const auto r =
        resolve("module top #(parameter real P = 3)\n"
                "           (output logic [6:0] o, output logic [7:0] n);\n"
                "  localparam real B = 1.5 > 1.0;\n"
                "  localparam real C = 7 / 2;\n"
                "  function automatic real half(input real a); half = a / 2; endfunction\n"
                "  function automatic real local_var(input int a);\n"
                "    shortreal t;\n"
                "    t = a;\n"
                "    return t / 2;\n"
                "  endfunction\n"
                "  function automatic real result(input int a); return a; endfunction\n"
                "  assign o = {P / 2 == 1.5, B / 2 == 0.5, C / 2 == 1.5, half(1) == 0.5,\n"
                "              half(1.5 > 1.0) == 0.5, local_var(1) == 0.5,\n"
                "              result(1) / 2 == 0.5};\n"
                "  real x;\n"
                "  always_comb begin\n"
                "    n = 0;\n"
                "    for(x = 0; x < 2; x = x + 1) n = n + (x / 2 == 0.5);\n"
                "  end\n"
                "endmodule\n",
                "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign o = { 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1 };"),
              std::string::npos)
        << r.verilog;
    EXPECT_NE(r.verilog.find("n = n + 1'b0;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("n = n + 1'b1;"), std::string::npos) << r.verilog;
}

// A real read where an integer is needed is rounded (IEEE 1800-2017
// §6.12.1): by a parameter or a system call.
TEST(PassesTransformation_ParamValue, real_value_of_an_integer)
{
    const auto r = resolve("module top #(parameter real W = 4)\n"
                           "           (input logic [7:0] a, output logic [31:0] o, p, m, s);\n"
                           "  localparam int M = W;\n"
                           "  localparam int N = -2.5;\n"
                           "  localparam logic [3:0] K = W / 8 + 2;\n"
                           "  localparam int C = $clog2(W);\n"
                           "  assign o = {K, 4'd0};\n"
                           "  assign p = N;\n"
                           "  assign m = C;\n"
                           "  assign s = a[M-1:0];\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign s = a[3:0];"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign o = { 4'd3, 4'd0 };"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign p = 32'shfffffffd;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign m = 2;"), std::string::npos) << r.verilog;
    EXPECT_EQ(r.verilog.find(".0"), std::string::npos) << r.verilog;
}

// A real is a truth value in a condition and after `!` (IEEE 1800-2017
// §11.4.7, §12.4), and a rounded number in a repeat count.
TEST(PassesTransformation_ParamValue, real_condition_and_count)
{
    const auto r = resolve(
        "module top #(parameter real W = 4, parameter real H = 0.4)\n"
        "           (output logic a, b, output logic [7:0] i, w, n, s, output logic [7:0] u);\n"
        "  function automatic int sel(input real k); if(k) sel = 1; else sel = 2; endfunction\n"
        "  function automatic int loops(input real k);\n"
        "    loops = 0;\n"
        "    while(k) begin loops = loops + 1; k = k - 1; end\n"
        "  endfunction\n"
        "  function automatic int times(input real k);\n"
        "    times = 0;\n"
        "    repeat(k) times = times + 1;\n"
        "  endfunction\n"
        "  generate if(!W) assign a = 1; else assign a = 0; endgenerate\n"
        "  generate if(H) assign b = 1; else assign b = 0; endgenerate\n"
        "  assign i = sel(3);\n"
        "  assign w = loops(3);\n"
        "  assign n = times(2.5);\n"
        "  assign s = H && 1'b1 ? 8'd7 : 8'd8;\n"
        "  always_comb begin u = 0; repeat(W / 2) u = u + 1; end\n"
        "endmodule\n",
        "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign a = 0;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign b = 1;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign i = 1;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign w = 3;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign n = 3;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign s = 8'd7;"), std::string::npos) << r.verilog;
    EXPECT_EQ(r.verilog.find("generate"), std::string::npos) << r.verilog;
    EXPECT_EQ(r.verilog.find("repeat(2"), std::string::npos) << r.verilog;
}
