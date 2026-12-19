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

// An unbased unsized literal takes the width of its context (IEEE 1800-2017
// §5.7.1). Inlining a parameter moves its value into the contexts that use
// it, so the value first gets the parameter's own width: `'1` in an 8-bit
// parameter read by a 16-bit net is 16'h00FF, not 16'hFFFF.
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

TEST(PassesTransformation_UnbasedUnsized, typed_localparam)
{
    const auto r = resolve("module top(output logic [15:0] w);\n"
                           "  localparam logic [7:0] P = '1;\n"
                           "  assign w = P;\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign w = 8'hff;"), std::string::npos) << r.verilog;
}

// No type: the value is self-determined, one bit (§6.20.2).
TEST(PassesTransformation_UnbasedUnsized, untyped_localparam)
{
    const auto r = resolve("module top(output logic [7:0] w, v);\n"
                           "  localparam P = '1;\n"
                           "  localparam signed S = '1;\n"
                           "  assign w = P;\n"
                           "  assign v = S;\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign w = 1'b1;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign v = 1'sb1;"), std::string::npos) << r.verilog;
}

// An integer atom is signed: all ones is -1, sign-extended where it is read.
TEST(PassesTransformation_UnbasedUnsized, int_parameter)
{
    const auto r = resolve("module top #(parameter int P = '1) (output logic [63:0] w);\n"
                           "  assign w = P;\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign w = 32'shffffffff;"), std::string::npos) << r.verilog;
}

// The range depends on another parameter, and a second localparam reads the
// first: the literal is sized once the range has folded, before it spreads.
TEST(PassesTransformation_UnbasedUnsized, dependent_range)
{
    const auto r = resolve("module top #(parameter W = 4) (output logic [15:0] w, v);\n"
                           "  localparam logic [W-1:0] P = '1;\n"
                           "  localparam logic [2*W-1:0] Q = P;\n"
                           "  assign w = P;\n"
                           "  assign v = Q;\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign w = 4'hf;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign v = 8'hf;"), std::string::npos) << r.verilog;
}

// An instance override takes the width of the overridden parameter.
TEST(PassesTransformation_UnbasedUnsized, parameter_override)
{
    auto params = std::make_shared<AST::ParamArg::List>();
    params->push_back(std::make_shared<AST::ParamArg>(
        std::make_shared<AST::UnbasedUnsizedConst>(AST::UnbasedUnsizedConst::ValueEnum::ONE), "P"));
    const auto r = resolve("module sub #(parameter logic [7:0] P = '0) (output logic [15:0] w);\n"
                           "  assign w = P;\n"
                           "endmodule\n",
                           "sub", params);
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign w = 8'hff;"), std::string::npos) << r.verilog;
}

// 'x and 'z become sized x/z literals; a leading x or z pads to the left.
TEST(PassesTransformation_UnbasedUnsized, x_and_z)
{
    const auto r = resolve("module top(output logic [15:0] w, v);\n"
                           "  localparam logic [7:0] X = 'x;\n"
                           "  localparam logic [3:0] Z = 'Z;\n"
                           "  assign w = X;\n"
                           "  assign v = Z;\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign w = 8'bx;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign v = 4'bz;"), std::string::npos) << r.verilog;
}

// A larger value expression is cast whole to the parameter's width: the
// literals inside fill it (§6.24.1), and the value keeps it where it lands,
// folded to the constant of that width.
TEST(PassesTransformation_UnbasedUnsized, nested_literal_cast)
{
    const auto r = resolve("module top #(parameter SEL = 1)\n"
                           "           (output logic [15:0] w, v, output logic [31:0] s);\n"
                           "  localparam logic [7:0] P = ~'0;\n"
                           "  localparam logic [7:0] Q = SEL ? '1 : '0;\n"
                           "  localparam int S = SEL ? '1 : '0;\n"
                           "  assign w = P;\n"
                           "  assign v = Q;\n"
                           "  assign s = S;\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign w = 8'hff;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign v = 8'hff;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign s = 32'shffffffff;"), std::string::npos) << r.verilog;
}

// Untyped, the parameter takes the width of its whole value expression
// (§6.20.2), which the literal inside it depends on: reported.
TEST(PassesTransformation_UnbasedUnsized, nested_literal_untyped_rejected)
{
    const auto r = resolve("module top(output logic [15:0] w);\n"
                           "  localparam P = ~'0;\n"
                           "  assign w = P;\n"
                           "endmodule\n",
                           "top");
    EXPECT_NE(r.rc, 0);
    EXPECT_NE(r.log.find("parameter 'P': an unbased unsized literal inside the value of an "
                         "untyped parameter"),
              std::string::npos)
        << r.log;
}

// A range that does not fold yet — a genvar — sizes the literal with a cast
// whose width is the range's: each unrolled block gets its own width.
TEST(PassesTransformation_UnbasedUnsized, genvar_range)
{
    const auto r = resolve("module top(output logic [15:0] y);\n"
                           "  for (genvar i = 0; i < 4; i++) begin : g\n"
                           "    localparam logic [i:0] M = '1;\n"
                           "    assign y[4*i+3:4*i] = M;\n"
                           "  end\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign y[3:0] = 1'('1);"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign y[15:12] = 4'('1);"), std::string::npos) << r.verilog;
}

// Outside parameters the literal stays as written: its context is where it
// was written, and the output keeps that context.
TEST(PassesTransformation_UnbasedUnsized, kept_in_place)
{
    const auto r = resolve("module top(input logic clk, input logic [7:0] a,\n"
                           "           output logic [7:0] q, y);\n"
                           "  always_ff @(posedge clk) q <= '1;\n"
                           "  assign y = a ^ '1;\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("q <= '1;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign y = a ^ '1;"), std::string::npos) << r.verilog;
}

// An enum item value fills the base type, `int` when unspecified (§6.19); the
// auto-increment continues from it.
TEST(PassesTransformation_UnbasedUnsized, enum_items)
{
    const auto r = resolve("module top(input logic clk, output logic [1:0] q,\n"
                           "           output logic [31:0] r);\n"
                           "  typedef enum logic [1:0] {A = '0, B, C = '1} st_t;\n"
                           "  typedef enum {X0 = '1, X1} i_t;\n"
                           "  st_t s;\n"
                           "  i_t t;\n"
                           "  always_ff @(posedge clk) begin\n"
                           "    s <= (s == A) ? C : B;\n"
                           "    t <= X1;\n"
                           "  end\n"
                           "  assign q = s;\n"
                           "  assign r = t;\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("s <= (s == 2'd0) ? 2'b11 : 1;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("t <= 0;"), std::string::npos) << r.verilog;
}

// An enum base type wider than a constant can hold is reported, never
// truncated into a narrower literal.
TEST(PassesTransformation_UnbasedUnsized, enum_width_bound)
{
    const auto r = resolve("module top(output logic y);\n"
                           "  typedef enum bit [64'd4294967296:0] {A = '1} e_t;\n"
                           "  assign y = 1'b0;\n"
                           "endmodule\n",
                           "top");
    EXPECT_NE(r.rc, 0);
    EXPECT_NE(r.log.find("enum item 'A': invalid base type width"), std::string::npos) << r.log;
}

// Generate selection compares with the literal sized to the other side
// (§11.6.1) or to the widest case item (§12.5): the '0 item matches MODE = 0,
// '1 matches 8'hff, never the default branch instead.
TEST(PassesTransformation_UnbasedUnsized, generate_selection)
{
    const auto r = resolve("module top #(parameter MODE = 0, parameter logic [7:0] M = 8'hff)\n"
                           "           (output logic [3:0] a, b, c);\n"
                           "  case (MODE)\n"
                           "    '0: begin : za assign a = 4'd1; end\n"
                           "    default: begin : zd assign a = 4'd2; end\n"
                           "  endcase\n"
                           "  case (M)\n"
                           "    8'h0f: begin : ma assign b = 4'd3; end\n"
                           "    '1: begin : mb assign b = 4'd1; end\n"
                           "    default: begin : md assign b = 4'd2; end\n"
                           "  endcase\n"
                           "  if (M == '1) begin : ia assign c = 4'd1; end\n"
                           "  else begin : ib assign c = 4'd2; end\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign a = 4'd1;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign b = 4'd1;"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("assign c = 4'd1;"), std::string::npos) << r.verilog;
    EXPECT_EQ(r.verilog.find("4'd2"), std::string::npos) << r.verilog;
}

// A case item that does not evaluate may be the matching one: the generate
// case is left unresolved rather than handed to its default branch.
TEST(PassesTransformation_UnbasedUnsized, generate_case_unresolved)
{
    const auto r = resolve("module top #(parameter MODE = 0) (input logic x,\n"
                           "                                  output logic [3:0] a);\n"
                           "  case (MODE)\n"
                           "    x: begin : za assign a = 4'd1; end\n"
                           "    default: begin : zd assign a = 4'd2; end\n"
                           "  endcase\n"
                           "endmodule\n",
                           "top");
    EXPECT_NE(r.verilog.find("case(0)"), std::string::npos) << r.verilog;
    EXPECT_NE(r.verilog.find("x: begin: za"), std::string::npos) << r.verilog;
}

// `genvar i = '0` starts at zero: the loop unrolls.
TEST(PassesTransformation_UnbasedUnsized, genvar_init)
{
    const auto r = resolve("module top(input logic [3:0] a, output logic [3:0] y);\n"
                           "  for (genvar i = '0; i < 4; i++) begin : g\n"
                           "    assign y[i] = a[3 - i];\n"
                           "  end\n"
                           "endmodule\n",
                           "top");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("assign y[0] = a[3];"), std::string::npos) << r.verilog;
    EXPECT_EQ(r.verilog.find("for"), std::string::npos) << r.verilog;
}

// A task inlined into an FSM takes a '1 argument at the formal's width: the
// body's 16-bit use reads 16'h00ff, not all ones.
TEST(PassesTransformation_UnbasedUnsized, task_argument)
{
    const auto r = resolve("module top(input logic clk, input logic rst_n,\n"
                           "           output logic [15:0] r16, output logic done);\n"
                           "  task put(input logic [7:0] a);\n"
                           "    begin\n"
                           "      r16 <= a;\n"
                           "      @(posedge clk);\n"
                           "    end\n"
                           "  endtask\n"
                           "  (* veriparse_fsm *)\n"
                           "  initial begin\n"
                           "    r16 <= '0; done <= 1'b0;\n"
                           "    @(posedge clk);\n"
                           "    put('1);\n"
                           "    done <= 1'b1;\n"
                           "    @(posedge clk);\n"
                           "  end\n"
                           "endmodule\n",
                           "top", AST::ParamArg::ListPtr(), /*fsm_elaboration*/ true);
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_NE(r.verilog.find("r16 <= 8'hff;"), std::string::npos) << r.verilog;
    EXPECT_EQ(r.verilog.find("r16 <= '1;"), std::string::npos) << r.verilog;
}
