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
    EXPECT_NE(r.verilog.find("assign z = 9;"), std::string::npos) << r.verilog;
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
