// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include "../../helpers/helpers.hpp"

#include <veriparse/AST/nodes.hpp>
#include <veriparse/generators/verilog_generator.hpp>
#include <veriparse/logger/logger.hpp>
#include <veriparse/parser/verilog.hpp>
#include <veriparse/passes/analysis/module.hpp>
#include <veriparse/passes/transformations/name_resolution.hpp>
#include <veriparse/passes/transformations/resolve_module.hpp>

#include <gtest/gtest.h>

#include <memory>
#include <regex>
#include <sstream>
#include <string>

using namespace Veriparse;

// What the passes that copy and dissolve a scope leave: each declaration has
// a name of its own (ADR-0030 §3).
namespace
{

struct Resolved
{
    int rc = 1;
    std::string verilog; ///< on one line, single spaces
    std::string log;
};

Resolved resolve(const std::string &body, const std::string &before = "",
                 const std::string &ports = "")
{
    Resolved result;
    auto oss = std::make_shared<std::ostringstream>();
    Logger::remove_all_sinks();
    Logger::add_stream_sink(oss);

    Parser::Verilog verilog;
    verilog.set_sv_mode(true);
    std::istringstream stream(before + "module top(" + ports +
                              "input logic [7:0] x, output logic [7:0] q);\n" + body +
                              "\nendmodule\n");
    if(verilog.parse(stream) == 0 && verilog.get_source() &&
       Passes::Transformations::NameResolution().run(verilog.get_source()) == 0) {
        Passes::Analysis::Module::ModulesMap modules;
        Passes::Analysis::Module::InterfacesMap interfaces;
        Passes::Analysis::Module::get_module_dictionary(verilog.get_source(), modules);
        Passes::Analysis::Module::get_interface_dictionary(verilog.get_source(), interfaces);
        Passes::Transformations::ResolveModule pass(AST::ParamArg::ListPtr(), modules, false, false,
                                                    nullptr, interfaces);
        result.rc = pass.run(modules["top"]);
        result.verilog = std::regex_replace(Generators::VerilogGenerator().render(modules["top"]),
                                            std::regex("\\s+"), " ");
    }

    Logger::flush();
    Logger::remove_all_sinks();
    result.log = oss->str();
    return result;
}

#define EXPECT_HAS(r, text) EXPECT_NE((r).verilog.find(text), std::string::npos) << (r).verilog

} // namespace

// The blocks a loop copies are in one scope then: their names differ.
TEST(PassesTransformation_LocalScopes, labels_in_a_loop)
{
    const auto r = resolve("always_comb begin q = 0; for (int i = 0; i < 2; i++)\n"
                           "  if (x[i]) begin : b logic [7:0] t; t = x; q = q + t; end end");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "if(x[0]) begin: b logic [7:0] t_i_0;");
    EXPECT_HAS(r, "if(x[1]) begin: b_i_1 logic [7:0] t_i_1;");
}

// Paths into generate loops, one inside the other and inside a block.
TEST(PassesTransformation_LocalScopes, paths_into_loops)
{
    const auto r = resolve("logic [7:0] t_i_0; assign t_i_0 = x;\n"
                           "if (1) begin : s for (genvar i = 0; i < 2; i++) begin : g\n"
                           "  logic [7:0] t; assign t = x + i;\n"
                           "  for (genvar j = 0; j < 2; j++) begin : h\n"
                           "    logic [7:0] t; assign t = x - j; end end end\n"
                           "assign q = s.g[0].t ^ s.g[1].h[0].t ^ t_i_0;");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "assign s__t_i_0_0 = x + 0;");
    EXPECT_HAS(r, "assign q = (s__t_i_0_0 ^ s__t_0_i_1_j_0) ^ t_i_0;");
}

// A subroutine copied from an interface: its names are those of another
// scope, the result of the function and the index of a loop included.
TEST(PassesTransformation_LocalScopes, interface_subroutine)
{
    const auto r = resolve("logic [7:0] t; assign t = p.get(x); assign q = t;",
                           "interface bus_if; logic [7:0] d; logic [7:0] e;\n"
                           "function automatic [7:0] get; input [7:0] d; reg [7:0] t; begin\n"
                           "  t = d ^ e; for (int i = 0; i < 2; i++) t = t + i; get = t; end\n"
                           "endfunction endinterface\n",
                           "bus_if p, ");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "t_0 = d ^ p.e;");
    EXPECT_HAS(r, "p_get = t_0;");
}

// The block of a process stays, so the path into one of its copies follows
// the label of that copy.
TEST(PassesTransformation_LocalScopes, process_blocks_in_a_generate_loop)
{
    const auto r = resolve("logic [7:0] w[2];\n"
                           "for (genvar g = 0; g < 2; g++) begin : gl\n"
                           "  always_comb begin : pb logic [7:0] v; v = x + g; end\n"
                           "  assign w[g] = pb.v; end\n"
                           "assign q = w[0] ^ gl[0].pb.v ^ gl[1].pb.v;");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "assign w[1] = pb_g_1.v_g_1;");
    EXPECT_HAS(r, "assign q = (w[0] ^ pb.v_g_0) ^ pb_g_1.v_g_1;");
}

// A path that starts inside the copy reads the block of that copy.
TEST(PassesTransformation_LocalScopes, paths_inside_a_generate_loop)
{
    const auto r = resolve("logic [7:0] w[2];\n"
                           "for (genvar g = 0; g < 2; g++) begin\n"
                           "  if (1) begin : s logic [7:0] t; assign t = x + g; end\n"
                           "  for (genvar h = 0; h < 2; h++) begin : l\n"
                           "    logic [7:0] u; assign u = s.t + h; end\n"
                           "  assign w[g] = l[1].u; end\n"
                           "assign q = w[0] ^ w[1];");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "s__t_g_1 = x + 1;");
    EXPECT_HAS(r, "assign u_g_1_h_1 = s__t_g_1 + 1;");
    EXPECT_HAS(r, "assign w[1] = u_g_1_h_1;");
}

// Two blocks of one label that end in the same scope: those of two generate
// blocks, and those of two loops, with the statement that disables one.
TEST(PassesTransformation_LocalScopes, labels_that_meet)
{
    const auto r =
        resolve("logic [7:0] a, b;\n"
                "if (1) begin : s always_comb begin : pb a = x + 1; end end\n"
                "if (1) begin : t always_comb begin : pb logic [7:0] v; v = x;\n"
                "  b = v; end end\n"
                "always_comb begin : pr q = t.pb.v;\n"
                "  for (int i = 0; i < 1; i++) if (x[i]) begin : c q = a; disable c; end\n"
                "  for (int i = 0; i < 1; i++) if (x[i]) begin : c q = b; disable c; end\n"
                "end");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "begin: pb a = x + 1;");
    EXPECT_HAS(r, "begin: pb_0 logic [7:0] v;");
    EXPECT_HAS(r, "q = pb_0.v;");
    EXPECT_HAS(r, "begin: c q = a; disable c;");
    EXPECT_HAS(r, "begin: c_0 q = b; disable c_0;");
}

// Both alternatives of a generate conditional may hold a block of one label
// (IEEE 1800-2017 §27.5), also one level down.
TEST(PassesTransformation_LocalScopes, labels_of_the_alternatives)
{
    const auto r =
        resolve("localparam P = 2;\n"
                "if (P == 1) begin : g if (1) begin : s logic [7:0] t;\n"
                "  assign t = x; end end\n"
                "else begin : g if (1) begin : s logic [7:0] t; assign t = x + 1; end end\n"
                "assign q = g.s.t;");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "s__t = x + 1;");
}
