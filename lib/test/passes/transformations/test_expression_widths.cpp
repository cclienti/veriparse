// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include "../../helpers/helpers.hpp"

#include <veriparse/AST/nodes.hpp>
#include <veriparse/generators/verilog_generator.hpp>
#include <veriparse/logger/logger.hpp>
#include <veriparse/parser/verilog.hpp>
#include <veriparse/passes/analysis/module.hpp>
#include <veriparse/passes/transformations/resolve_module.hpp>
#include <veriparse/passes/transformations/variable_folding.hpp>

#include <gtest/gtest.h>

#include <memory>
#include <sstream>
#include <string>

using namespace Veriparse;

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

// The width and the sign of a constant expression come from its operands
// and from its context (IEEE 1800-2017 §11.6, §11.8; ADR-0027). The folded
// constant has the value the expression has where it stands.

// Where an expression is self-determined it is evaluated at its own
// width: a carry out of that width is lost.
TEST(PassesTransformation_ExpressionWidths, self_determined)
{
    const auto r = resolve("module top(input logic a, output logic [4:0] c, output logic e,\n"
                           "           output logic [2:0] s, d, output logic [15:0] n,\n"
                           "           output logic [3:0] p);\n"
                           "  localparam P = 3'd7 + 3'd1;\n"
                           "  assign c = {3'd7 + 3'd1, a, a};\n"
                           "  assign e = (3'd7 + 3'd1) == 3'd0;\n"
                           "  assign s = (3'd7 + 3'd1) >> 1;\n"
                           "  assign d = (3'd7 + 3'd1) / 3'd2;\n"
                           "  assign n = {8'hff >> 1, (8'hff + 1'b1) >> 1};\n"
                           "  assign p = {P, a};\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign c = { 3'd0, a, a };"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign e = 1'b1;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign s = 3'd0;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign d = 3'd0;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign n = { 8'h7f, 8'h0 };"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign p = { 3'd0, a };"), std::string::npos) << r.verilog;
}

// An assignment gives its source the width of its destination when that
// one is wider: the carry is kept, and a negation covers every bit.
TEST(PassesTransformation_ExpressionWidths, assignment_width)
{
    const auto r = resolve("module top(output logic [7:0] y, i, z, output logic [8:0] w,\n"
                           "           output logic [2:0] t);\n"
                           "  localparam logic [7:0] Q = 3'd7 + 3'd1;\n"
                           "  logic [7:0] v = 3'd7 + 3'd1;\n"
                           "  assign y = 3'd7 + 3'd1;\n"
                           "  assign i = ~4'h3;\n"
                           "  assign w = 8'd200 + 8'd100;\n"
                           "  assign t = 8'd200 + 8'd100;\n"
                           "  assign z = Q ^ v;\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("logic [7:0] v = 8'd8;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign y = 8'd8;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign i = 8'hfc;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign w = 9'd300;"), std::string::npos) << r.verilog;
    // A narrower destination: the expression keeps its own width.
    EXPECT_NE(r.verilog.find("assign t = 8'd44;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign z = 8'd8 ^ v;"), std::string::npos) << r.verilog;
}

// Beside a signal the context is not known. An expression folds there only
// when its value is the same in every context; otherwise it is left as
// written.
TEST(PassesTransformation_ExpressionWidths, any_context)
{
    const auto r = resolve("module top(input logic [7:0] a, input logic signed [7:0] s,\n"
                           "           output logic [7:0] x, y, z, output logic c);\n"
                           "  assign x = a + (3'd2 + 3'd3);\n"
                           "  assign y = a + (3'd7 + 3'd1);\n"
                           "  assign z = a & ~4'h3;\n"
                           "  assign c = s < (4'sd3 - 4'sd5);\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign x = a + 3'd5;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign y = a + (3'd7 + 3'd1);"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign z = a & ~4'h3;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign c = s < 4'sd3 - 4'sd5;"), std::string::npos) << r.verilog;
}

// An expression is signed only when all its operands are (§11.8.1). A
// comparison of signed operands is signed, an arithmetic shift fills with
// the sign, and one unsigned operand makes the whole expression unsigned.
TEST(PassesTransformation_ExpressionWidths, sign)
{
    const auto r = resolve("module top(input logic a, output logic lt, ltu,\n"
                           "           output logic [8:0] sh, shu, output logic [4:0] dv);\n"
                           "  assign lt = (4'sd3 - 4'sd5) < 4'sd0;\n"
                           "  assign ltu = (4'sd3 - 4'sd5) < 4'd0;\n"
                           "  assign sh = {-8'sd4 >>> 1, a};\n"
                           "  assign shu = {(-8'sd4 + 8'd0) >>> 1, a};\n"
                           "  assign dv = {-4'sd7 / 4'sd2, a};\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    // -2 and -3: a negative constant is written as its bits in a
    // concatenation.
    EXPECT_NE(r.verilog.find("assign lt = 1'b1;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign ltu = 1'b0;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign sh = { 8'sd254, a };"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign shu = { 8'd126, a };"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign dv = { 4'sd13, a };"), std::string::npos) << r.verilog;
}

// An expression with an unsized operand is evaluated as before: the
// unsized number is at least as wide as anything a design computes with
// it, so no carry is lost.
TEST(PassesTransformation_ExpressionWidths, unsized_operand)
{
    const auto r = resolve("module top #(parameter W = 8)\n"
                           "           (output logic [W-1:0] y, output logic [7:0] z, k);\n"
                           "  assign y = '0;\n"
                           "  assign z = (3'd7 + 3'd1) + 1;\n"
                           "  assign k = W * 2 - 1;\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("output logic [7:0] y"), std::string::npos) << r.verilog;
    // One sized unsigned operand makes the expression unsigned, 32 bits.
    EXPECT_NE(r.verilog.find("assign z = 32'd9;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign k = 15;"), std::string::npos) << r.verilog;
}

// A value computed by a function keeps the carry its return variable
// holds, and a division by zero has no constant value.
TEST(PassesTransformation_ExpressionWidths, function_and_no_value)
{
    const auto r = resolve("module top(input logic a, output logic [9:0] y,\n"
                           "           output logic [3:0] q);\n"
                           "  function automatic logic [8:0] add(input logic [7:0] u, v);\n"
                           "    add = u + v;\n"
                           "  endfunction\n"
                           "  assign y = {add(8'd200, 8'd100), a};\n"
                           "  assign q = {3'd4 / 3'd0, a};\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign y = { 9'd300, a };"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign q = { (3'd4 / 3'd0), a };"), std::string::npos) << r.verilog;
}

// A size cast evaluates its operand at the wider of the two widths: the
// operand is assigned to a vector of that size (§6.24.1).
TEST(PassesTransformation_ExpressionWidths, size_cast)
{
    const auto r =
        resolve("module top(input logic a, output logic [8:0] y, output logic [16:0] z,\n"
                "           output logic [2:0] n, output int i);\n"
                "  assign y = {8'(4'd15 + 4'd1), a};\n"
                "  assign z = {16'(8'sd127 + 8'sd1), a};\n"
                "  assign n = {2'(4'd15 + 4'd1), a};\n"
                "  assign i = int'(4'd15 + 4'd1);\n"
                "endmodule\n",
                "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign y = { 8'd16, a };"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign z = { 16'sd128, a };"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign n = { 2'd0, a };"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("int'(4'd15 + 4'd1)"), std::string::npos) << r.verilog;
}

// The case expression and the items are sized to the widest of them before
// they are compared (§12.5).
TEST(PassesTransformation_ExpressionWidths, case_width)
{
    const auto r = resolve("module top(output logic [7:0] c, d);\n"
                           "  localparam [1:0] S = 2'd3;\n"
                           "  always_comb begin\n"
                           "    case (3'd7 + 3'd1)\n"
                           "      4'd8: c = 1;\n"
                           "      default: c = 2;\n"
                           "    endcase\n"
                           "    case (S + 2'd1)\n"
                           "      2'd0: d = 3;\n"
                           "      default: d = 4;\n"
                           "    endcase\n"
                           "  end\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("c = 1;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("d = 3;"), std::string::npos) << r.verilog;
}

// A call has the width of the function's return type, whatever the body
// assigned; and an assignment to a function's return variable does not
// take the width of a variable of the same name.
TEST(PassesTransformation_ExpressionWidths, function_return_width)
{
    const auto r =
        resolve("module top(output logic c, output logic [3:0] y, output logic [7:0] z);\n"
                "  function automatic logic [7:0] f(input logic [7:0] x);\n"
                "    f = 4'd3;\n"
                "  endfunction\n"
                "  function automatic logic [3:0] f1(input logic x);\n"
                "    f1 = (4'd15 + 4'd1) >> 1;\n"
                "  endfunction\n"
                "  function automatic logic [7:0] g(input logic x);\n"
                "    logic [7:0] f1;\n"
                "    f1 = {8{x}};\n"
                "    g = f1;\n"
                "  endfunction\n"
                "  assign c = (f(8'd1) + 4'd15) > 4'd3;\n"
                "  assign y = f1(c);\n"
                "  assign z = g(c);\n"
                "endmodule\n",
                "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign c = 1'b1;"), std::string::npos) << r.verilog;
    EXPECT_EQ(r.verilog.find("f1 = 8'd8"), std::string::npos) << r.verilog;
}

// An unsized number is an operand of 32 bits (§5.7.1, Table 11-21), signed
// when it is a plain decimal number: one unsigned operand makes the
// expression unsigned, and a value wraps at 32 bits.
TEST(PassesTransformation_ExpressionWidths, unsized_width)
{
    const auto r = resolve("module top(input logic [7:0] a, output logic c0, c1, c2,\n"
                           "           output logic [7:0] y, output logic [63:0] z, w, v);\n"
                           "  localparam P = 1 << 40;\n"
                           "  assign c0 = -1 > 8'd5;\n"
                           "  assign c1 = ('d3 - 'd5) > 0;\n"
                           "  assign c2 = (3 - 5) > 0;\n"
                           "  assign y = (4'd3 - 4'd5) / 2;\n"
                           "  assign z = 1 << 40;\n"
                           "  assign w = P;\n"
                           "  assign v = a + (4 - (1'b1 != 1'b0));\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign c0 = 1'b1;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign c1 = 1'b1;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign c2 = 1'b0;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign y = 32'd2147483647;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign z = 64'sd1099511627776;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign w = 0;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign v = a + 32'd3;"), std::string::npos) << r.verilog;
}

// An expression of plain numbers folds to the plain number that computes
// the same integer in every context, negative or not; an operator that is
// not of a ring (a division) is left for the context to compute.
TEST(PassesTransformation_ExpressionWidths, unsized_any_context)
{
    const auto r = resolve("module top #(parameter W = 0)\n"
                           "           (input logic [63:0] a, output logic [63:0] x, y, z);\n"
                           "  assign x = a + (W - 1);\n"
                           "  assign y = a + (W - 1) * 3;\n"
                           "  assign z = a + (W - 1) / 2;\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign x = a + -1;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign y = a + -3;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign z = a + -1 / 2;"), std::string::npos) << r.verilog;
}

// A negative integer parameter is an operand of 32 bits, which an unsigned
// expression extends with zeros (§11.8.2): it is written with its bits,
// where `-1` would be negated at the width of the expression.
TEST(PassesTransformation_ExpressionWidths, negative_parameter)
{
    const auto r = resolve("module top(input logic [63:0] a, output logic [63:0] x, y,\n"
                           "           output logic signed [63:0] s);\n"
                           "  localparam N = -1;\n"
                           "  localparam int M = -2;\n"
                           "  assign x = a + N;\n"
                           "  assign y = a + M;\n"
                           "  assign s = N;\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign x = a + 32'shffffffff;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign y = a + 32'shfffffffe;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign s = 32'shffffffff;"), std::string::npos) << r.verilog;
}

// An unsized number with a base is unsigned: it keeps its base when it is
// written, and `'d5` is the 32-bit `32'd5`. A bound of a range is written
// as a plain number.
TEST(PassesTransformation_ExpressionWidths, unsized_base)
{
    const auto r = resolve("module top(input logic [7:0] a, output logic [7:0] x, y,\n"
                           "           output logic [4 - (1'b1 != 1'b0):0] p);\n"
                           "  assign x = a + 'h10;\n"
                           "  assign y = a + 'd5;\n"
                           "  assign p = '0;\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign x = a + 'h10;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign y = a + 32'd5;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("output logic [3:0] p"), std::string::npos) << r.verilog;
}

// An integer is signed whatever the base of the number it is given.
TEST(PassesTransformation_ExpressionWidths, integer_holder)
{
    const auto r = resolve("module top(output logic c0, c1, c2, c3, c4, f0);\n"
                           "  localparam int M = 'h10;\n"
                           "  localparam integer K = 'h10;\n"
                           "  localparam CL = $clog2('h10);\n"
                           "  localparam U = 'h10;\n"
                           "  function automatic int f(input int x);\n"
                           "    f = 'h10;\n"
                           "  endfunction\n"
                           "  assign c0 = (M - 17) > 0;\n"
                           "  assign c1 = (K - 17) > 0;\n"
                           "  assign c2 = (CL - 5) < 0;\n"
                           "  assign c3 = (f(0) - 17) > 0;\n"
                           "  assign c4 = (U - 17) > 0;\n"
                           "  integer k;\n"
                           "  always_comb begin\n"
                           "    f0 = 0;\n"
                           "    for (k = 'h0; k < 2; k = k + 1) if ((k - 1) < 0) f0 = 1;\n"
                           "  end\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign c0 = 1'b0;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign c1 = 1'b0;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign c2 = 1'b1;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign c3 = 1'b0;"), std::string::npos) << r.verilog;
    // No type: the parameter is unsigned as its value is.
    EXPECT_NE(r.verilog.find("assign c4 = 1'b1;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("f0 = 1;"), std::string::npos) << r.verilog;
}

// The lowest integer is a 32-bit operand too.
TEST(PassesTransformation_ExpressionWidths, lowest_integer)
{
    const auto r = resolve("module top(input logic [63:0] a, output logic [63:0] s);\n"
                           "  function automatic int g(input int x);\n"
                           "    g = -2147483648;\n"
                           "  endfunction\n"
                           "  assign s = a + g(0);\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign s = a + 32'sh80000000;"), std::string::npos) << r.verilog;
}

// A position written with a base is a plain number in the output.
TEST(PassesTransformation_ExpressionWidths, position_with_base)
{
    const auto r = resolve("module top(input logic [7:0] b, output logic ['d7:0] dd,\n"
                           "           output logic [7:0] m, output logic [15:0] rr);\n"
                           "  logic [7:0] mem ['d3:0];\n"
                           "  assign dd = b;\n"
                           "  assign m = mem['d2];\n"
                           "  assign rr = {'d2{b}};\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("output logic [7:0] dd"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("logic [7:0] mem [3:0];"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign m = mem[2];"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign rr = { 2{ b } };"), std::string::npos) << r.verilog;
}

// The name of a declaration in an unrolled loop is made of the value of
// the loop variable, not of the way the constant is written.
TEST(PassesTransformation_ExpressionWidths, loop_scope_name)
{
    const auto r = resolve("module top(input logic [7:0] b, input logic [63:0] a,\n"
                           "           output logic [1:0] od, oh, on);\n"
                           "  genvar i;\n"
                           "  for (i = 'd0; i < 'd2; i = i + 'd1) begin : gd\n"
                           "    wire [7:0] td = b + i;\n"
                           "    assign od[i] = td[0];\n"
                           "  end\n"
                           "  for (i = 'h0; i < 'h2; i = i + 'h1) begin : gh\n"
                           "    wire [7:0] th = b + i;\n"
                           "    assign oh[i] = th[0];\n"
                           "  end\n"
                           "  for (i = -1; i < 1; i = i + 1) begin : gn\n"
                           "    wire [63:0] tn = a + i;\n"
                           "    assign on[i + 1] = tn[0];\n"
                           "  end\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    for(const char *name :
        {"td_i_0 =", "td_i_1 =", "th_i_0 =", "th_i_1 =", "tn_i_m1 =", "tn_i_0 ="}) {
        EXPECT_NE(r.verilog.find(name), std::string::npos) << name << "\n" << r.verilog;
    }
    EXPECT_EQ(r.verilog.find("_i_32"), std::string::npos) << r.verilog;
    EXPECT_EQ(r.verilog.find("_i_'"), std::string::npos) << r.verilog;
}

// A variable holds a value at its declared width and sign, not at the
// width of the number assigned.
TEST(PassesTransformation_ExpressionWidths, variable_declared_type)
{
    const auto r = resolve("module top(output logic c0, output logic [63:0] s,\n"
                           "           output logic [7:0] n, output logic [3:0] w);\n"
                           "  function automatic logic f0(input int x);\n"
                           "    logic [63:0] v;\n"
                           "    v = 'h10;\n"
                           "    f0 = (v - 17) > 0;\n"
                           "  endfunction\n"
                           "  function automatic logic [63:0] f1(input int x);\n"
                           "    logic signed [63:0] m;\n"
                           "    m = -1;\n"
                           "    f1 = 64'd0 + m;\n"
                           "  endfunction\n"
                           "  function automatic logic [7:0] f2(input int x);\n"
                           "    logic [3:0] q;\n"
                           "    q = 300;\n"
                           "    f2 = q + 8'd0;\n"
                           "  endfunction\n"
                           "  function automatic logic [3:0] f3(input int x);\n"
                           "    logic [3:0] k;\n"
                           "    f3 = 0;\n"
                           "    for (k = 4'd14; k != 4'd2; k = k + 1) f3 = f3 + 1;\n"
                           "  endfunction\n"
                           "  assign c0 = f0(0);\n"
                           "  assign s = f1(0);\n"
                           "  assign n = f2(0);\n"
                           "  assign w = f3(0);\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    // An unsigned 64-bit variable: 16 - 17 does not go below zero.
    EXPECT_NE(r.verilog.find("assign c0 = 1'b1;"), std::string::npos) << r.verilog;
    // -1 in 64 signed bits is all ones.
    EXPECT_NE(r.verilog.find("assign s = 64'd18446744073709551615;"), std::string::npos)
        << r.verilog;
    // 300 in four bits is 12.
    EXPECT_NE(r.verilog.find("assign n = 8'd12;"), std::string::npos) << r.verilog;
    // A 4-bit loop variable wraps: 14, 15, 0, 1.
    EXPECT_NE(r.verilog.find("assign w = 4'd4;"), std::string::npos) << r.verilog;
}

// A genvar is a signed integer whatever the number it starts from.
TEST(PassesTransformation_ExpressionWidths, genvar_type)
{
    const auto r = resolve("module top(output logic [1:0] od);\n"
                           "  genvar i;\n"
                           "  for (i = 'd0; i < 'd2; i = i + 'd1) begin : g\n"
                           "    assign od[i] = (i - 1) < 0;\n"
                           "  end\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign od[0] = 1'b1;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign od[1] = 1'b0;"), std::string::npos) << r.verilog;
}

// One name declared with two types has no type: the integer among them is
// not held at the width of the other.
TEST(PassesTransformation_ExpressionWidths, variable_two_types)
{
    const auto r = resolve("module top(output logic [7:0] n, m);\n"
                           "  initial begin : b0\n"
                           "    logic [3:0] q;\n"
                           "    q = 5;\n"
                           "    m = q + 8'd1;\n"
                           "  end\n"
                           "  initial begin : b1\n"
                           "    integer q;\n"
                           "    q = 100;\n"
                           "    n = q + 8'd1;\n"
                           "  end\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("m = 8'd6;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("n = 32'd101;"), std::string::npos) << r.verilog;
}

// A loop variable declared in the header is an integer, whatever else
// has its name.
TEST(PassesTransformation_ExpressionWidths, loop_header_variable)
{
    const auto r = resolve("module top(input logic [19:0] a, output logic [19:0] y,\n"
                           "           output logic [3:0] o);\n"
                           "  logic [3:0] i;\n"
                           "  assign i = a[3:0];\n"
                           "  assign o = i;\n"
                           "  always_comb for (int i = 0; i < 20; i++) y[i] = a[i];\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("y[19] = a[19];"), std::string::npos) << r.verilog;
}

// A variable too narrow for its bound never leaves the loop: the loop is
// reported and left as written.
TEST(PassesTransformation_ExpressionWidths, loop_without_end)
{
    const auto r = resolve("module top(input logic [15:0] a, output logic [15:0] y);\n"
                           "  logic [3:0] k;\n"
                           "  always_comb for (k = 0; k < 16; k = k + 1) y[k] = a[k];\n"
                           "endmodule\n",
                           "top");
    EXPECT_NE(r.log.find("the loop does not end"), std::string::npos) << r.log;
    EXPECT_EQ(r.verilog.find("y[0] = a[0];"), std::string::npos) << r.verilog;
}

// A call in a value assigned is evaluated once: a recursive function
// stays linear.
TEST(PassesTransformation_ExpressionWidths, recursive_function_once)
{
    const auto r = resolve("module top(output logic [7:0] n);\n"
                           "  function automatic int f(input int x);\n"
                           "    int t;\n"
                           "    if (x == 0) f = 0;\n"
                           "    else begin\n"
                           "      t = f(x - 1);\n"
                           "      f = t + 1;\n"
                           "    end\n"
                           "  endfunction\n"
                           "  localparam P = f(40);\n"
                           "  assign n = P;\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign n = 40;"), std::string::npos) << r.verilog;
}

// A declaration in an unrolled body has a name of its own in each
// iteration: a loop nested there still finds its type.
TEST(PassesTransformation_ExpressionWidths, nested_loop_variable_type)
{
    const auto r = resolve("module top(input logic [15:0] a, output logic [15:0] y);\n"
                           "  for (genvar i = 0; i < 1; i++) begin : g\n"
                           "    logic [3:0] j;\n"
                           "    always_comb begin\n"
                           "      y = '0;\n"
                           "      for (j = 4'd14; j != 4'd2; j = j + 1) y[j] = a[j + 4'd8];\n"
                           "    end\n"
                           "  end\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    // Four bits: 14 + 8 is 6, and 15 is followed by 0.
    EXPECT_NE(r.verilog.find("y[14] = a[6];"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("y[1] = a[9];"), std::string::npos) << r.verilog;
}

// A real assigned to an integral variable is rounded.
TEST(PassesTransformation_ExpressionWidths, real_to_integral)
{
    const auto r = resolve("module top(output logic [7:0] o2, o3);\n"
                           "  function automatic logic [7:0] f2(input int x);\n"
                           "    integer n;\n"
                           "    n = 2.7;\n"
                           "    f2 = n;\n"
                           "  endfunction\n"
                           "  function automatic logic [7:0] f3(input int x);\n"
                           "    logic signed [7:0] n;\n"
                           "    n = -2.5;\n"
                           "    f3 = n;\n"
                           "  endfunction\n"
                           "  assign o2 = f2(0);\n"
                           "  assign o3 = f3(0);\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign o2 = 8'd3;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign o3 = 8'd253;"), std::string::npos) << r.verilog;
}

// The cap on unrolled iterations applies to the loops LoopUnrolling
// unrolls: a loop of exactly the cap is unrolled, a longer one is left.
TEST(PassesTransformation_ExpressionWidths, loop_unroll_cap)
{
    const char *text = "module top(input logic [7:0] a, output logic [7:0] y);\n"
                       "  always_comb for (int i = 0; i < 8; i++) y[i] = a[7 - i];\n"
                       "endmodule\n";
    using Passes::Transformations::VariableFolding;
    VariableFolding::set_max_unroll_iterations(8);
    const auto exact = resolve(text, "top");
    VariableFolding::set_max_unroll_iterations(7);
    const auto capped = resolve(text, "top");
    VariableFolding::set_max_unroll_iterations(VariableFolding::default_max_unroll_iterations);

    EXPECT_NE(exact.verilog.find("y[7] = a[0];"), std::string::npos) << exact.verilog;
    EXPECT_NE(capped.log.find("unroll limit of 7 iterations"), std::string::npos) << capped.log;
    EXPECT_EQ(capped.verilog.find("y[7] = a[0];"), std::string::npos) << capped.verilog;
}

// A loop of exactly the cap is interpreted in a function too, and a
// repeat loop over the cap is left as written.
TEST(PassesTransformation_ExpressionWidths, loop_cap_in_function_and_repeat)
{
    const char *text = "module top(input logic [7:0] a, output logic [7:0] n, y);\n"
                       "  function automatic int f(input int x);\n"
                       "    f = 0;\n"
                       "    for (int i = 0; i < 8; i++) f = f + 1;\n"
                       "  endfunction\n"
                       "  localparam P = f(0);\n"
                       "  assign n = P;\n"
                       "  always_comb begin\n"
                       "    y = a;\n"
                       "    repeat (9) y = y + 8'd1;\n"
                       "  end\n"
                       "endmodule\n";
    using Passes::Transformations::VariableFolding;
    VariableFolding::set_max_unroll_iterations(8);
    const auto r = resolve(text, "top");
    VariableFolding::set_max_unroll_iterations(VariableFolding::default_max_unroll_iterations);

    EXPECT_NE(r.verilog.find("assign n = 8;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("repeat"), std::string::npos) << r.verilog;
    EXPECT_NE(r.log.find("unroll limit of 8 iterations"), std::string::npos) << r.log;
}

// A function whose narrow loop variable never fails the condition is given
// up at once, not interpreted up to the cap.
TEST(PassesTransformation_ExpressionWidths, function_loop_without_end)
{
    const auto r = resolve("module top(output logic [7:0] n);\n"
                           "  function automatic logic [7:0] f(input logic [7:0] a);\n"
                           "    logic [3:0] k;\n"
                           "    f = 0;\n"
                           "    for (k = 0; k < 16; k = k + 1) f = f + 1;\n"
                           "  endfunction\n"
                           "  assign n = f(8'd0);\n"
                           "endmodule\n",
                           "top");
    EXPECT_EQ(r.log.find("unroll limit"), std::string::npos) << r.log;
    EXPECT_NE(r.log.find("it does not end"), std::string::npos) << r.log;
    EXPECT_NE(r.verilog.find("f(8'd0)"), std::string::npos) << r.verilog;
}

// A recursive function that does not fold fails once per level.
TEST(PassesTransformation_ExpressionWidths, recursive_function_fails_once)
{
    const auto r = resolve("module top(output logic [7:0] n);\n"
                           "  function automatic int f(input int x);\n"
                           "    int t;\n"
                           "    if (x == 0) begin\n"
                           "      case (x)\n"
                           "        0: f = 0;\n"
                           "      endcase\n"
                           "    end else begin\n"
                           "      t = f(x - 1);\n"
                           "      f = t + 1;\n"
                           "    end\n"
                           "  endfunction\n"
                           "  localparam P = f(40);\n"
                           "  assign n = P;\n"
                           "endmodule\n",
                           "top");
    EXPECT_NE(r.verilog.find("f(40)"), std::string::npos) << r.verilog;
}

// A comparison or a logical operator gives one bit, of real operands too
// (IEEE 1800-2017 §11.3.1): its place in a concatenation is one bit wide.
TEST(PassesTransformation_ExpressionWidths, real_operands_give_one_bit)
{
    const auto r = resolve("module top(output logic [9:0] c, output logic [3:0] d);\n"
                           "  localparam real R = 1.5;\n"
                           "  localparam logic [3:0] L = {R > 1, 1 > R, R == 1.5, R != 1.5};\n"
                           "  assign c = {R < 2.0, R > 2.0, R <= 1.5, R >= 1.6, R == 1.5,\n"
                           "              R != 1.5, R && 1'b1, R && 0.0, 0.0 || R, 0.0 || 1'b0};\n"
                           "  assign d = L;\n"
                           "endmodule\n",
                           "top");
    EXPECT_NE(r.verilog.find("assign c = { 1'b1, 1'b0, 1'b1, 1'b0, 1'b1, 1'b0, 1'b1, 1'b0, 1'b1, "
                             "1'b0 };"),
              std::string::npos)
        << r.verilog;
    EXPECT_NE(r.verilog.find("assign d = 4'ha;"), std::string::npos) << r.verilog;
}

// An unbased unsized literal is one unsigned bit where it is
// self-determined, and sets every bit of its context otherwise (IEEE
// 1800-2017 §5.7.1). '0 has one value in every context; '1 folds where the
// width is known, and is left as written beside a signal.
TEST(PassesTransformation_ExpressionWidths, unbased_unsized_operand)
{
    const auto r = resolve("module top(input logic [7:0] a, output logic [15:0] n, w,\n"
                           "           output logic [7:0] t, x, y, v, output logic [4:0] c);\n"
                           "  assign n = ~'0;\n"
                           "  assign w = '1 - 8'd3;\n"
                           "  assign t = '1 - 8'd3;\n"
                           "  assign x = a + ('0 + 4'd2);\n"
                           "  assign y = a + ('1 + 4'd0);\n"
                           "  assign c = {'1 + 4'd0, a[0]};\n"
                           "  assign v = (8'd1 << '1) + (8'd3 ** '1);\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign n = 16'hffff;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign w = 16'hfffc;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign t = 8'hfc;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign x = a + 4'h2;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign y = a + ('1 + 4'd0);"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign c = { 4'hf, a[0] };"), std::string::npos) << r.verilog;
    // A shift amount and an exponent are self-determined: one bit.
    EXPECT_NE(r.verilog.find("assign v = 8'd5;"), std::string::npos) << r.verilog;
}
