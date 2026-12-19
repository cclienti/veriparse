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
// a name of its own (ADR-0030 §3) and stands before the statements (§4).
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

// Nested blocks and constant branches.
TEST(PassesTransformation_LocalScopes, dissolved_blocks)
{
    const auto r = resolve("always_comb begin logic [7:0] t; t = x;\n"
                           "  if (1) begin logic [7:0] t; t = x + 1; q = t; end\n"
                           "  begin localparam P = 4; logic [3:0] u; u = x; q = q + u + P; end\n"
                           "  q = q ^ t; end");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "begin logic [7:0] t; logic [7:0] t_0; logic [3:0] u; t = x; t_0 = x + 1;");
}

// An automatic variable takes its initial value at each entry, where the
// block was; a static one once, with its declaration (§6.21).
TEST(PassesTransformation_LocalScopes, initial_values)
{
    const auto r = resolve("always_comb begin q = x;\n"
                           "  begin automatic logic [7:0] a = q; q = a + 1; end\n"
                           "  begin static logic [7:0] s = 5; q = q + s; end\n"
                           "  begin const automatic logic [7:0] c = q; q = c ^ x; end end");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "begin automatic logic [7:0] a; static logic [7:0] s = 5; "
                  "automatic logic [7:0] c; q = x; a = q; q = a + 1; q = q + s; c = q;");
}

// A variable that does not say its lifetime has the one of the subroutine.
TEST(PassesTransformation_LocalScopes, lifetime_of_the_subroutine)
{
    const auto r = resolve("function automatic [7:0] f(input [7:0] v); f = v;\n"
                           "  if (1) begin logic [7:0] t = f + 1; f = t; end endfunction\n"
                           "assign q = f(x);");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "logic [7:0] t; f = v; t = f + 1; f = t;");
}

// The copies of a loop, when a signal has the name one of them would take.
TEST(PassesTransformation_LocalScopes, loop_copies)
{
    const auto r =
        resolve("logic [7:0] t_i_0; assign t_i_0 = x;\n"
                "always_comb begin q = t_i_0;\n"
                "  for (int i = 0; i < 2; i++) begin logic [7:0] t; t = q + i; q = t; end\n"
                "  repeat (2) begin logic [7:0] u; u = q + 3; q = u; end end");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "logic [7:0] t_i_0_0; logic [7:0] t_i_1; logic [7:0] u_0; logic [7:0] u_1; "
                  "q = t_i_0; t_i_0_0 = q + 0; q = t_i_0_0; t_i_1 = q + 1; q = t_i_1; "
                  "u_0 = q + 3; q = u_0; u_1 = q + 3; q = u_1;");
}

// A static variable read as the iteration before left it is one variable.
TEST(PassesTransformation_LocalScopes, variable_kept_by_a_loop)
{
    const auto r = resolve("always_comb begin q = 0; for (int i = 0; i < 2; i++) begin\n"
                           "  logic [7:0] t; static logic [7:0] s = 1; logic [7:0] w;\n"
                           "  if (i == 0) t = x; if (x[0]) w = 1; else w = 2; q = q + t + s + w;\n"
                           "end end");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "begin logic [7:0] t; static logic [7:0] s = 1; logic [7:0] w_i_0; "
                  "logic [7:0] w_i_1; q = 0; t = x;");
    EXPECT_HAS(r, "q = ((q + t) + s) + w_i_0;");
    EXPECT_HAS(r, "q = ((q + t) + s) + w_i_1;");
}

// Without a lifetime, Verilator gives an initial value once and Vivado at each
// iteration (§6.21 does not allow the form): refused in a loop that unrolls.
TEST(PassesTransformation_LocalScopes, err_initial_value_in_a_loop)
{
    const auto r = resolve("always_comb for (int i = 0; i < 2; i++) begin\n"
                           "  int m = i * 2; q[i] = x[m]; end");
    EXPECT_NE(r.rc, 0);
    EXPECT_NE(r.log.find("write 'automatic' or 'static'"), std::string::npos) << r.log;
    const auto s = resolve("always_comb begin q = 0; for (int i = 0; i < 2; i++) begin\n"
                           "  if (x[i]) begin static logic [7:0] m = 5; m = m + 1; q = m; end\n"
                           "end end");
    EXPECT_NE(s.rc, 0);
    EXPECT_NE(s.log.find("declare it before the loop"), std::string::npos) << s.log;
}

// The other forms have one meaning.
TEST(PassesTransformation_LocalScopes, initial_values_in_a_loop)
{
    const auto r = resolve("always_comb begin q = 0; for (int i = 0; i < 2; i++) begin\n"
                           "  automatic int m = i * 2; const int k = 3; q = q + m + k; end end");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "m_i_0 = 0; q = (q + m_i_0) +");
    EXPECT_HAS(r, "m_i_1 = 2; q = (q + m_i_1) +");
}

// A marked process takes the value at each entry (ADR-0014 §6).
TEST(PassesTransformation_LocalScopes, initial_value_in_a_loop_of_a_machine)
{
    const auto r = resolve("(* veriparse_fsm *) initial begin q <= 0; @(posedge x[0]);\n"
                           "  for (int i = 0; i < 2; i++) begin logic [7:0] m = 5;\n"
                           "    m = m + x; q <= m; @(posedge x[0]); end end");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "m_i_0 = 5;");
    EXPECT_HAS(r, "m_i_1 = 5;");
}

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
                           "assign q = w[0] ^ w[1];");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "assign w[0] = pb.v_g_0;");
    EXPECT_HAS(r, "assign w[1] = pb_g_1.v_g_1;");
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
                "always_comb begin : pr q = b;\n"
                "  for (int i = 0; i < 1; i++) if (x[i]) begin : c q = a; disable c; end\n"
                "  for (int i = 0; i < 1; i++) if (x[i]) begin : c q = b; disable c; end\n"
                "end");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "begin: pb a = x + 1;");
    EXPECT_HAS(r, "begin: pb_0 logic [7:0] v;");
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

// The arms of a generate case may share a label (§27.5), as those of an if.
TEST(PassesTransformation_LocalScopes, label_shared_by_the_arms_of_a_case)
{
    const auto r = resolve("localparam C = 2;\n"
                           "case (C) 1: begin : g logic [7:0] t; assign t = x; end\n"
                           "  2: begin : g logic [7:0] t; assign t = x + 2; end\n"
                           "  default: begin : g logic [7:0] t; assign t = x + 3; end endcase\n"
                           "assign q = g.t;");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "assign g__t = x + 2;");
    EXPECT_HAS(r, "assign q = g__t;");
}

// The blocks of an unnamed generate region (§27.6): hidden from the module,
// they may have the label of one of its blocks, and loops of their own.
TEST(PassesTransformation_LocalScopes, unnamed_generate_region)
{
    const auto r = resolve("logic [7:0] a, b;\n"
                           "for (genvar i = 0; i < 2; i++) begin : g\n"
                           "  logic [7:0] t; assign t = x + i; end\n"
                           "if (1) begin for (genvar i = 0; i < 2; i++) begin : g\n"
                           "  logic [7:0] t; assign t = x - i; end\n"
                           "  assign b = g[1].t; end\n"
                           "assign a = g[1].t; assign q = a ^ b;");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "assign t_i_1 = x + 1;");
    EXPECT_HAS(r, "assign a = t_i_1;");
    EXPECT_HAS(r, "assign genblk1__t_0_i_1 = x - 1;");
    EXPECT_HAS(r, "assign b = genblk1__t_0_i_1;");
}

// A generate block and a process with one label, one of them hidden in an
// unnamed region: the hidden one takes another label.
TEST(PassesTransformation_LocalScopes, label_of_a_process_and_of_a_generate_block)
{
    const auto r = resolve("logic [7:0] a, b;\n"
                           "if (1) begin : g logic [7:0] t; assign t = x + 1; assign a = t; end\n"
                           "if (1) begin always_comb begin : g\n"
                           "  logic [7:0] t; t = x + 2; b = t; end end\n"
                           "assign q = a ^ b ^ g.t;");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "assign g__t = x + 1;");
    EXPECT_HAS(r, "assign q = (a ^ b) ^ g__t;");
    const auto s = resolve("logic [7:0] a, b;\n"
                           "always_comb begin : p logic [7:0] t; t = x + 2; b = t; end\n"
                           "if (1) begin if (1) begin : p\n"
                           "  logic [7:0] t; assign t = x + 1; assign a = t; end end\n"
                           "assign q = a ^ b ^ p.t;");
    ASSERT_EQ(s.rc, 0) << s.log;
    EXPECT_HAS(s, "assign q = (a ^ b) ^ p.t;");
}

// Two marked processes in two unnamed regions with the same labels.
TEST(PassesTransformation_LocalScopes, labels_of_two_machines)
{
    const auto r = resolve("logic [7:0] a, b;\n"
                           "if (1) begin (* veriparse_fsm *) initial begin : main a <= 0;\n"
                           "  @(posedge x[0]); forever begin : run a <= a + x;\n"
                           "  @(posedge x[0]); end end end\n"
                           "if (1) begin (* veriparse_fsm *) initial begin : main b <= 0;\n"
                           "  @(posedge x[0]); forever begin : run b <= b + x;\n"
                           "  @(posedge x[0]); end end end\n"
                           "assign q = a ^ b;");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "begin: main ");
    EXPECT_HAS(r, "begin: main_0 ");
}

// A loop that never runs, and a constant that reads nothing, have one
// meaning without a lifetime.
TEST(PassesTransformation_LocalScopes, initial_values_with_one_meaning)
{
    const auto r = resolve("localparam N = 0;\n"
                           "always_comb begin q = x; for (int i = 0; i < N; i++) begin\n"
                           "  int k = i; q = q + k; end end");
    ASSERT_EQ(r.rc, 0) << r.log;
    const auto s = resolve("always_comb begin q = 0; for (int i = 0; i < 2; i++) begin\n"
                           "  const logic [1:0][7:0] c = {8'd1, 8'd2}; q = q + c[i] + x; end end");
    ASSERT_EQ(s.rc, 0) << s.log;
    const auto t = resolve("always_comb begin q = 0; for (int i = 0; i < 2; i++) begin\n"
                           "  const logic [7:0] c = x + i; q = q + c; end end");
    EXPECT_NE(t.rc, 0);
}

// A task that only a marked process calls takes the value at each entry, as
// the process does (ADR-0014 §6). Called by another process too, it is
// refused.
TEST(PassesTransformation_LocalScopes, initial_value_in_a_loop_of_a_task_of_a_machine)
{
    const std::string task = "task t0(input logic [7:0] v); logic [7:0] s; s = 0;\n"
                             "  for (int i = 0; i < 2; i++) begin logic [7:0] m = 5;\n"
                             "    m = m + v; s = s + m; end q <= s; endtask\n"
                             "(* veriparse_fsm *) initial begin q <= 0; @(posedge x[0]);\n"
                             "  forever begin t0(x); @(posedge x[0]); end end\n";
    const auto r = resolve(task);
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "m_i_1 = 5;");
    const auto s = resolve(task + "logic [7:0] w; always_comb t0(w);");
    EXPECT_NE(s.rc, 0);
    EXPECT_NE(s.log.find("write 'automatic' or 'static'"), std::string::npos) << s.log;
}

// A subroutine is a scope of its own (§23.6): a block in it may have the
// label of a generate block or of a process of the module.
TEST(PassesTransformation_LocalScopes, label_of_a_block_of_a_subroutine)
{
    const std::string function = "function automatic logic [7:0] f(input logic [7:0] v);\n"
                                 "  logic [7:0] r; r = v;\n"
                                 "  if (v[0]) begin : lc logic [7:0] t; t = v + 1; r = t; end\n"
                                 "  return r; endfunction\n";
    const auto r = resolve(function + "if (1) begin : lc logic [7:0] t; assign t = x + 3; end\n"
                                      "assign q = lc.t ^ f(x);");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "assign lc__t_0 = x + 3;");
    const auto s =
        resolve(function + "logic [7:0] a;\n"
                           "always_comb begin : lc logic [7:0] t; t = x + 3; a = t; end\n"
                           "assign q = a ^ f(x);");
    ASSERT_EQ(s.rc, 0) << s.log;
    const auto t = resolve(function + "logic [7:0] a;\n"
                                      "if (1) begin if (1) begin : lc\n"
                                      "  logic [7:0] t; assign t = x + 3; end\n"
                                      "  assign a = lc.t; end\n"
                                      "assign q = a ^ f(x);");
    ASSERT_EQ(t.rc, 0) << t.log;
}

// The alternatives of one path have one label, also when a block of another
// path took it first.
TEST(PassesTransformation_LocalScopes, label_of_the_alternatives_of_a_nested_path)
{
    const std::string arms = "if (%) begin : g if (1) begin : a if (1) begin : h\n"
                             "  logic [7:0] t; assign t = x + 1; end end end\n"
                             "else begin : g\n"
                             "  if (1) begin : b if (1) begin : h\n"
                             "    logic [7:0] t; assign t = x + 2; end end\n"
                             "  if (1) begin : a if (1) begin : h\n"
                             "    logic [7:0] t; assign t = x + 3; end end\n"
                             "end\n"
                             "assign q = g.a.h.t;";
    for(const char *selected : {"1", "0"}) {
        std::string body = arms;
        body.replace(body.find('%'), 1, selected);
        const auto r = resolve(body);
        ASSERT_EQ(r.rc, 0) << r.log;
        EXPECT_HAS(r, "assign q = h__t;");
        EXPECT_HAS(r, std::string("assign h__t = x + ") + (*selected == '1' ? "1;" : "3;"));
    }
}

// The label of a marked process hidden in an unnamed region and a function
// of that name: the process takes a new label.
TEST(PassesTransformation_LocalScopes, label_of_a_machine_and_a_function)
{
    const auto r = resolve("logic [7:0] w;\n"
                           "if (1) begin (* veriparse_fsm *) initial begin : f w <= 0;\n"
                           "  @(posedge x[0]); forever begin w <= w + x; @(posedge x[0]); end\n"
                           "end end\n"
                           "function [7:0] f(input [7:0] v); reg [7:0] t;\n"
                           "  begin t = v + 1; f = t; end endfunction\n"
                           "assign q = f(x) ^ w;");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "begin: f_0 ");
    EXPECT_HAS(r, "assign q = f(x) ^ w;");
}

// A path into the procedural code has one label, the block of a process
// found from where the path is written.
TEST(PassesTransformation_LocalScopes, path_into_a_block_of_a_process)
{
    const auto r = resolve("logic [7:0] a, b;\n"
                           "always_comb begin : p logic [7:0] t; t = x + 1;\n"
                           "  begin : n logic [7:0] u; u = t + 1; end a = n.u; end\n"
                           "if (1) begin : g assign b = p.t; end\n"
                           "assign q = a ^ b ^ p.t;");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "a = n__u;");
    EXPECT_HAS(r, "assign b = p.t;");
    EXPECT_HAS(r, "assign q = (a ^ b) ^ p.t;");
}

// A path written inside the block it names is the plain name of the local:
// in the body of a loop, in a block inside it, and when the label is one
// that two blocks have.
TEST(PassesTransformation_LocalScopes, path_written_inside_its_block)
{
    const std::vector<std::string> bodies = {
        "for (int i = 0; i < 2; i++) begin : lb logic [7:0] t; t = x + i; q = q ^ lb.t; end",
        "for (int i = 0; i < 2; i++) begin : lb logic [7:0] t; t = x + i;\n"
        "  begin : lc logic [7:0] u; u = lb.t; q = q ^ lc.u; end end",
        "for (int i = 0; i < 2; i++) begin\n"
        "  begin : lb logic [7:0] t; t = x + i; q = q ^ lb.t; end end",
        "begin : lb logic [7:0] t; t = x + 1; q = q ^ lb.t; end\n"
        "begin : lc begin : lb logic [7:0] t; t = x + 2; q = q ^ lb.t; end end",
        // A member of a structure of the block.
        "begin : lb struct packed {logic [3:0] hi; logic [3:0] lo;} s; s = x;\n"
        "  q = {4'd0, lb.s.hi}; end",
    };
    for(const std::string &body : bodies) {
        const auto r = resolve("always_comb begin q = x;\n" + body + " end");
        ASSERT_EQ(r.rc, 0) << body << "\n" << r.log;
        EXPECT_EQ(r.verilog.find("lb."), std::string::npos) << r.verilog;
        EXPECT_EQ(r.verilog.find("lc."), std::string::npos) << r.verilog;
    }
}

// Two processes in the arms of a generate conditional may have blocks of one
// label: the path is read in the block it is written in.
TEST(PassesTransformation_LocalScopes, path_written_inside_its_block_in_two_arms)
{
    const std::string process = "always_comb begin q = x; for (int i = 0; i < 2; i++)\n"
                                "  begin : lb logic [7:0] t; t = x + i; q = q ^ lb.t; end end\n";
    const auto r = resolve("if (1) " + process + "else " + process);
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_EQ(r.verilog.find("lb."), std::string::npos) << r.verilog;
}

// A path written beside the block it names, both in the body of a loop: the
// block is dissolved, and each copy reads its own local.
TEST(PassesTransformation_LocalScopes, path_beside_its_block_in_a_loop)
{
    const auto r = resolve("always_comb begin q = x;\n"
                           "  for (int i = 0; i < 2; i++) begin\n"
                           "    begin : n logic [7:0] u; u = x + i; end\n"
                           "    q = q ^ n.u; end end");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "q = q ^ n__u_i_0;");
    EXPECT_HAS(r, "q = q ^ n__u_i_1;");
}

// A member of a structure declared in a block of a process is not read
// through a path: the member select would be left in the output.
TEST(PassesTransformation_LocalScopes, err_member_of_a_local_of_a_process_block)
{
    const auto r = resolve("always_comb begin : p\n"
                           "  struct packed {logic [3:0] hi; logic [3:0] lo;} s; s = x; end\n"
                           "assign q = {4'd0, p.s.hi};");
    ASSERT_NE(r.rc, 0);
    EXPECT_NE(r.log.find("member of 's'"), std::string::npos) << r.log;
}

// Inside a function that returns a structure, its name followed by another
// one is a member of the return value, also when an argument or a block of
// the function has that name.
TEST(PassesTransformation_LocalScopes, member_of_the_return_value)
{
    const std::string type = "typedef struct packed {logic [3:0] hi; logic [3:0] lo;} pkt_t;\n";
    const auto r = resolve(type + "function automatic pkt_t make(input logic [3:0] hi,\n"
                                  "                              input logic [3:0] lo);\n"
                                  "  make.hi = hi; begin : lo make.lo = lo; end endfunction\n"
                                  "assign q = make(x[7:4], x[3:0]);");
    ASSERT_EQ(r.rc, 0) << r.log;
    EXPECT_HAS(r, "make[7:4] = hi;");
    EXPECT_HAS(r, "make[3:0] = lo_0;");
}

// Nothing outside a generate block without a name names what it declares
// (IEEE 1800-2017 §27.6): a path to a block or a subroutine in it is refused,
// whatever the block is, and read from inside it as any other.
TEST(PassesTransformation_LocalScopes, err_path_into_an_unnamed_generate_block)
{
    const std::string hidden = "if (1) begin\n"
                               "  always_comb begin : p logic [7:0] t; t = x + 1;\n"
                               "    begin : n logic [7:0] u; u = t; end end\n"
                               "  function logic [7:0] ff(input logic [7:0] v); logic [7:0] k;\n"
                               "    k = v; ff = k; endfunction\n"
                               "  if (1) begin : h logic [7:0] w; assign w = ff(x); end\n"
                               "end\n";
    const std::vector<std::string> readers = {
        "assign q = p.t;", "assign q = p.n.u;",   "assign q = ff.k;",
        "assign q = h.w;", "assign q = top.p.t;", "if (1) begin : r assign q = h.w; end",
    };
    for(const std::string &reader : readers) {
        const auto r = resolve(hidden + reader);
        EXPECT_NE(r.rc, 0) << reader;
        EXPECT_NE(r.log.find("is declared in a generate block without a name, and nothing "
                             "outside that block can name it (IEEE 1800-2017 §27.6)"),
                  std::string::npos)
            << reader << r.log;
    }
    // Through a generate block that has a name.
    const auto g = resolve("if (1) begin : g if (1) begin\n"
                           "  if (1) begin : h logic [7:0] w; assign w = x; end\n"
                           "end end\n"
                           "assign q = g.h.w;");
    EXPECT_NE(g.rc, 0);
    EXPECT_NE(g.log.find("'h' is declared in a generate block without a name"), std::string::npos)
        << g.log;
    // A block the module sees is the one the path names.
    const auto v = resolve("if (1) begin if (1) begin : h logic [7:0] w; assign w = x; end end\n"
                           "if (1) begin : h logic [7:0] w; assign w = x + 1; end\n"
                           "assign q = h.w;");
    EXPECT_EQ(v.rc, 0) << v.log;
    // Inside the generate block the labels are visible.
    const auto s = resolve("if (1) begin\n"
                           "  always_comb begin : p logic [7:0] t; t = x + 1; end\n"
                           "  if (1) begin : h logic [7:0] w; assign w = p.t; end\n"
                           "  assign q = p.t ^ h.w;\n"
                           "end");
    EXPECT_EQ(s.rc, 0) << s.log;
    EXPECT_HAS(s, "assign q = p.t ^ h__w;");
}

// Any other path into the procedural code is refused: through a block, a
// generate block or the name of the module, and into a subroutine.
TEST(PassesTransformation_LocalScopes, err_path_into_the_procedural_code)
{
    const std::string process = "always_comb begin : p logic [7:0] t; t = x;\n"
                                "  begin : n logic [7:0] u; u = t; end end\n";
    const std::string task = "task put(input logic [7:0] v, output logic [7:0] o);\n"
                             "  begin : n logic [7:0] u; u = v; o = u; end endtask\n"
                             "logic [7:0] w; always_comb put(x, w);\n";
    const std::string function = "function [7:0] f(input [7:0] v); reg [7:0] t;\n"
                                 "  begin t = v + 1; f = t; end endfunction\n";
    const std::vector<std::string> bodies = {
        process + "assign q = p.n.u;",
        process + "assign q = top.p.t;",
        "if (1) begin : g " + process + "end assign q = g.p.t;",
        task + "assign q = put.v;",
        task + "assign q = put.n.u;",
        function + "assign q = f(x) ^ f.t;",
        // Inside the function too, where its name is else the return value.
        "function [7:0] f(input [7:0] v); reg [7:0] t;\n"
        "  begin t = v + 1; f = f.t; end endfunction\n"
        "assign q = f(x);",
        // And when its return type is a named one without members.
        "typedef logic [7:0] byte_t;\n"
        "function byte_t f(input [7:0] v); reg [7:0] t;\n"
        "  begin t = v + 1; f = f.t; end endfunction\n"
        "assign q = f(x);",
        // In a generate arm that is not selected: the paths are read before
        // the arms are chosen.
        process + "if (0) begin : d logic [7:0] w; assign w = p.n.u; end assign q = p.t;",
        // One of the alternatives of the path is a block of a process.
        "if (0) begin : g always_comb begin : p logic [7:0] t; t = x; end end\n"
        "else begin : g if (1) begin : p logic [7:0] t; assign t = x + 1; end end\n"
        "assign q = g.p.t;",
        "task put(input logic [7:0] v, output logic [7:0] o);\n"
        "  begin : n logic [7:0] u; u = v; end o = n.u; endtask\n"
        "always_comb put(x, q);",
    };
    for(const std::string &body : bodies) {
        const auto r = resolve(body);
        EXPECT_NE(r.rc, 0) << body;
        EXPECT_NE(r.log.find("goes into a subroutine, or into a block of a process by more "
                             "than its label"),
                  std::string::npos)
            << body << r.log;
    }
}
