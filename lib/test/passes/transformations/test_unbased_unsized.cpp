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
                 const AST::ParamArg::ListPtr &params = AST::ParamArg::ListPtr())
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
            Passes::Transformations::ResolveModule resolve_module(params, modules_map);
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
    EXPECT_NE(r.verilog.find("assign v = 4'hf;"), std::string::npos) << r.verilog;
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

// A literal inside a larger value expression has no width of its own to give
// it: reported, never inlined with the width of wherever it lands.
TEST(PassesTransformation_UnbasedUnsized, nested_literal_rejected)
{
    const auto r = resolve("module top(output logic [15:0] w);\n"
                           "  localparam logic [7:0] P = ~'0;\n"
                           "  assign w = P;\n"
                           "endmodule\n",
                           "top");
    EXPECT_NE(r.rc, 0);
    EXPECT_NE(r.log.find("parameter 'P': an unbased unsized literal inside the value"),
              std::string::npos)
        << r.log;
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
