// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include "../../helpers/helpers.hpp"

#include <veriparse/AST/nodes.hpp>
#include <veriparse/generators/verilog_generator.hpp>
#include <veriparse/logger/logger.hpp>
#include <veriparse/parser/verilog.hpp>
#include <veriparse/passes/transformations/scope_resolution.hpp>

#include <gtest/gtest.h>

#include <memory>
#include <regex>
#include <sstream>
#include <string>

using namespace Veriparse;

// Two scopes may declare the same name (IEEE 1800-2017 §23.9). The pass
// gives the inner declarations names of their own (ADR-0030 §2).
namespace
{

struct Resolved
{
    int rc = 1;
    std::string verilog; ///< on one line, single spaces
    std::string log;
    Passes::Transformations::ScopeResolution::Renamed renamed;
};

Resolved resolve(const std::string &body)
{
    Resolved result;
    auto oss = std::make_shared<std::ostringstream>();
    Logger::remove_all_sinks();
    Logger::add_stream_sink(oss);

    Parser::Verilog verilog;
    verilog.set_sv_mode(true);
    std::istringstream stream("module top(input logic [7:0] x, output logic [7:0] q);\n" + body +
                              "\nendmodule\n");
    if(verilog.parse(stream) == 0 && verilog.get_source()) {
        Passes::Transformations::ScopeResolution pass;
        result.rc = pass.run(verilog.get_source());
        result.renamed = pass.renamed();
        result.verilog = std::regex_replace(
            Generators::VerilogGenerator().render(verilog.get_source()), std::regex("\\s+"), " ");
    }

    Logger::flush();
    Logger::remove_all_sinks();
    result.log = oss->str();
    return result;
}

#define EXPECT_HAS(r, text) EXPECT_NE((r).verilog.find(text), std::string::npos) << (r).verilog

} // namespace

// Nothing changes without a collision, and the names of the module never do.
TEST(PassesTransformation_ScopeResolution, no_collision)
{
    const auto r = resolve("logic [7:0] t; assign t = x;\n"
                           "always_comb begin logic [7:0] u; u = t; q = u; end");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "logic [7:0] u; u = t; q = u;");
}

// A block local under the name of a signal, then of another block.
TEST(PassesTransformation_ScopeResolution, blocks)
{
    const auto r = resolve("logic [7:0] t; assign t = x;\n"
                           "always_comb begin\n"
                           "  q = t;\n"
                           "  begin logic [7:0] t; logic [7:0] v; t = x; v = t; q = q + v; end\n"
                           "  begin logic [7:0] v; v = t; q = q + v; end\n"
                           "end");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "q = t;");
    EXPECT_HAS(r, "logic [7:0] t_0; logic [7:0] v; t_0 = x; v = t_0; q = q + v;");
    EXPECT_HAS(r, "logic [7:0] v_0; v_0 = t; q = q + v_0;");
}

// A new name is free of every name of the module, read or declared.
TEST(PassesTransformation_ScopeResolution, fresh_name)
{
    const auto r = resolve("logic [7:0] t, t_0; assign t = x; assign t_0 = x;\n"
                           "always_comb begin logic [7:0] t; logic [7:0] t_1; t = t_0; t_1 = t;\n"
                           "  q = t_1; end");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "t_2 = t_0; t_1 = t_2; q = t_1;");
}

// The type is read before the name is declared, and follows its scope.
TEST(PassesTransformation_ScopeResolution, types)
{
    const auto r = resolve("logic [7:0] t; assign t = x;\n"
                           "always_comb begin\n"
                           "  logic [$bits(t)-1:0] w; logic [3:0] t; logic [$bits(t)-1:0] u;\n"
                           "  t = x[3:0]; u = t; w = u; q = w;\n"
                           "end");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "logic [$bits(t)-1:0] w; logic [3:0] t_0; logic [$bits(t_0)-1:0] u;");
}

// The arguments and locals of a subroutine; a default value is read where
// the subroutine is declared (§13.5.3).
TEST(PassesTransformation_ScopeResolution, subroutines)
{
    const auto r = resolve("localparam P = 3;\n"
                           "function automatic logic [7:0] f(input logic [7:0] x);\n"
                           "  localparam P = 9; return x + P; endfunction\n"
                           "task automatic t(input logic [7:0] x, input logic [7:0] d = x);\n"
                           "  q = x + d + P; endtask\n"
                           "always_comb t(f(x));");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "f(input logic [7:0] x_0); localparam P_0 = 9; return (x_0 + P_0);");
    EXPECT_HAS(r, "t(input logic [7:0] x_1, input logic [7:0] d = x); q = (x_1 + d) + P;");
    EXPECT_HAS(r, "t(f(x))");
}

// `input a; reg a;` is one argument, declared in two parts.
TEST(PassesTransformation_ScopeResolution, argument_in_body)
{
    const auto r = resolve("function [7:0] f; input [7:0] x; reg [7:0] x; f = x + 1; endfunction\n"
                           "assign q = f(x);");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "input [7:0] x_0; reg [7:0] x_0; f = x_0 + 1;");
}

// An index shadows; two loops side by side may share one.
TEST(PassesTransformation_ScopeResolution, loop_index)
{
    const auto r = resolve("localparam i = 5;\n"
                           "always_comb begin q = x + i;\n"
                           "  for (int i = 0; i < 2; i++) q = q + i;\n"
                           "  for (int k = 0; k < 2; k++) q = q + k;\n"
                           "  for (int k = 0; k < 2; k++) for (int k = 0; k < 2; k++) q = q + k;\n"
                           "end");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "q = x + i;");
    EXPECT_HAS(r, "for(int i_0=0; i_0<2; i_0=i_0+1) q = q + i_0;");
    EXPECT_HAS(r, "for(int k=0; k<2; k=k+1) q = q + k;");
    EXPECT_HAS(r, "for(int k_0=0; k_0<2; k_0=k_0+1) q = q + k_0;");
}

// The items of a generate block have no order. The alternatives of one name
// declare it alike: a path reads the one that is selected (§27.5).
TEST(PassesTransformation_ScopeResolution, generate_blocks)
{
    const auto r = resolve("logic [7:0] w; assign w = x;\n"
                           "if (1) begin : g assign w = x + 1; logic [7:0] w; end\n"
                           "else begin : g logic [7:0] w; assign w = x + 2; end\n"
                           "assign q = w ^ g.w;");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "assign w_0 = x + 1;");
    EXPECT_HAS(r, "assign w_0 = x + 2;");
    EXPECT_HAS(r, "assign q = w ^ g.w_0;");
}

// A path is followed block by block, from the module name too.
TEST(PassesTransformation_ScopeResolution, paths)
{
    const auto r = resolve("logic [7:0] t; assign t = x;\n"
                           "if (1) begin : o if (1) begin : blk logic [7:0] t; assign t = x;\n"
                           "end end\n"
                           "function [7:0] f(input [7:0] t); f = t; endfunction\n"
                           "assign q = o.blk.t ^ top.o.blk.t ^ f(t);");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "assign q = (o.blk.t_0 ^ top.o.blk.t_0) ^ f(t);");
    EXPECT_EQ(r.renamed.at("o.blk.").names.at("t"), "t_0");
    EXPECT_EQ(r.renamed.at("f.").names.at("t"), "t_1");
}

// What the reader of another module is told of the blocks no path goes into:
// a subroutine, a block of a process, and one declared in a generate block
// without a name. A name the module declares is not one of them, whatever
// block has it for a label elsewhere.
TEST(PassesTransformation_ScopeResolution, record_of_the_refused_blocks)
{
    const auto r = resolve("struct packed { logic [3:0] hi; logic [3:0] lo; } s;\n"
                           "assign s = x;\n"
                           "logic [7:0] k; assign k = x;\n"
                           "if (1) begin\n"
                           "  always_comb begin : s logic [7:0] t; t = x; end\n"
                           "  if (1) begin : h logic [7:0] w; assign w = x; end\n"
                           "end\n"
                           "always_comb begin begin : k logic [7:0] t; t = x; end end\n"
                           "always_comb begin : p logic [7:0] t; t = x; q = t; end\n"
                           "task put(input logic [7:0] v); endtask");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_EQ(r.renamed.count("s."), 0u);
    EXPECT_EQ(r.renamed.count("k."), 0u);
    ASSERT_EQ(r.renamed.count("h."), 1u);
    EXPECT_TRUE(r.renamed.at("h.").hidden);
    ASSERT_EQ(r.renamed.count("p."), 1u);
    EXPECT_TRUE(r.renamed.at("p.").procedural);
    EXPECT_FALSE(r.renamed.at("p.").hidden);
    ASSERT_EQ(r.renamed.count("put."), 1u);
    EXPECT_TRUE(r.renamed.at("put.").procedural);
}

// The enumerators of a range, and those of a member of a structure, are
// declared where the type is (§6.19): a local of that name hides no read.
TEST(PassesTransformation_ScopeResolution, enumerators)
{
    const auto r = resolve("enum logic [2:0] {A[3]} e;\n"
                           "struct packed { enum logic [1:0] {P0, P1} m; } s;\n"
                           "always_comb begin e = A1; s.m = P1; end\n"
                           "function [7:0] f(input [7:0] A1, P1); f = A1 + P1; endfunction\n"
                           "assign q = f(x, x);");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "e = A1; s.m = P1;");
    EXPECT_HAS(r, "f = A1_0 + P1_0;");
}

// The names of something else: the ports of an instance, the members of a
// structure, the key of a pattern.
TEST(PassesTransformation_ScopeResolution, names_of_others)
{
    const auto r = resolve("typedef struct packed {logic [3:0] hi; logic [3:0] lo;} s_t;\n"
                           "logic [7:0] w; assign w = x;\n"
                           "if (1) begin : g logic [7:0] w; sub u(.w(w)); end\n"
                           "s_t s; logic hi; assign hi = 1;\n"
                           "always_comb begin localparam hi = 1; s = '{hi: 4'd1, lo: 4'd2};\n"
                           "  q = s.hi + hi; end");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, ".w (w_0)");
    EXPECT_HAS(r, "'{hi: 4'd1, lo: 4'd2}");
    EXPECT_HAS(r, "q = s.hi + hi_0;");
}

// The enumerators of a variable are declared beside it (§6.19).
TEST(PassesTransformation_ScopeResolution, enumerators_of_a_range_or_a_member)
{
    const auto r = resolve("typedef enum logic [1:0] {A, B} e_t; e_t e; assign e = B;\n"
                           "always_comb begin enum logic [1:0] {C, B} a, b; a = B; b = a;\n"
                           "  q = b ^ C; end");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "a = B_0;");
    EXPECT_HAS(r, "assign e = B;");
}

TEST(PassesTransformation_ScopeResolution, err_declared_twice)
{
    const auto r = resolve("always_comb begin logic [7:0] t; logic [3:0] t; t = x; q = t; end");
    EXPECT_NE(r.rc, 0);
    EXPECT_NE(r.log.find("'t' is declared twice in the same scope"), std::string::npos) << r.log;
}

// A local is not visible past its block: taking the read for it would hide
// the mistake.
TEST(PassesTransformation_ScopeResolution, err_read_outside)
{
    const auto r = resolve("always_comb begin begin logic [7:0] t; t = x; end q = t; end");
    EXPECT_NE(r.rc, 0);
    EXPECT_NE(r.log.find("'t' is read outside the scope that declares it"), std::string::npos)
        << r.log;
}
