// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include "../../helpers/helpers.hpp"

#include <veriparse/passes/transformations/fsm_task_inliner.hpp>
#include <veriparse/passes/transformations/subroutine_port_normalizer.hpp>
#include <veriparse/generators/verilog_generator.hpp>
#include <veriparse/passes/analysis/module.hpp>
#include <veriparse/importers/yaml_importer.hpp>
#include <veriparse/parser/verilog.hpp>
#include <veriparse/AST/nodes.hpp>
#include <gtest/gtest.h>
#include <sstream>
#include <string>

using namespace Veriparse;

static TestHelpers test_helpers("lib/test/passes/transformations/testcases/");

// The pass on its own: the golden is the inlined-but-not-lowered process
// — the labelled call-site blocks, the hoisted registers, and the
// induced commits still wrapped in their (* veriparse_fsm_capture *) /
// (* veriparse_fsm_copyout *) markers, the pass's output contract.
#define TEST_CORE_SV                                                                               \
    ENABLE_LOGGER;                                                                                 \
                                                                                                   \
    Parser::Verilog verilog;                                                                       \
    verilog.set_sv_mode(true);                                                                     \
    verilog.parse(test_helpers.get_sv_filename(test_name));                                        \
    AST::Node::Ptr source = verilog.get_source();                                                  \
    ASSERT_TRUE(source != nullptr);                                                                \
                                                                                                   \
    Passes::Analysis::Module::ModulesMap modules_map;                                              \
    Passes::Analysis::Module::get_module_dictionary(source, modules_map);                          \
    ASSERT_TRUE(modules_map.count(test_name) == 1);                                                \
    const auto &module = modules_map[test_name];                                                   \
                                                                                                   \
    ASSERT_EQ(0, Passes::Transformations::FsmTaskInliner().run(module));                           \
    ASSERT_AST_IS_TREE(module); /* pass output must stay a proper tree */                          \
    test_helpers.render_node_to_verilog_file(module, test_string + ".v");                          \
    test_helpers.render_node_to_yaml_file(module, test_string + ".yaml");                          \
                                                                                                   \
    /* A second run is a no-op: the calls are gone. */                                             \
    ASSERT_EQ(0, Passes::Transformations::FsmTaskInliner().run(module));                           \
    test_helpers.render_node_to_yaml_file(module, test_string + "_rerun.yaml");                    \
                                                                                                   \
    std::string test_ref_suffix = "refs/fsm_inline_";                                              \
    const std::string ref_filename = test_ref_suffix + test_name;                                  \
    AST::Node::Ptr module_ref =                                                                    \
        Importers::YAMLImporter().import(test_helpers.get_yaml_filename(ref_filename).c_str());    \
    ASSERT_TRUE(module_ref != nullptr);                                                            \
                                                                                                   \
    ASSERT_TRUE(module_ref->is_equal(*module, false))

// The one-task sequencer with the rolled countdown: the capture markers
// ride the copy-ins through the post-substitution unroll (§7.4).
TEST(PassesTransformation_FsmTaskInliner, fsm_task1) { TEST_CORE_SV; }
// Nested calls: the inner expansion's copy-out into the outer formal
// arrives marked, and both fully-inlined definitions are dropped.
TEST(PassesTransformation_FsmTaskInliner, fsm_task_nest0) { TEST_CORE_SV; }
// Defaults fill omitted actuals before expansion (§13.5.3).
TEST(PassesTransformation_FsmTaskInliner, fsm_dflt0) { TEST_CORE_SV; }
// Early return restructures to the block's end before splicing (§13.3).
TEST(PassesTransformation_FsmTaskInliner, fsm_ret0) { TEST_CORE_SV; }
// The task statements stand directly in its body, with no begin-end.
TEST(PassesTransformation_FsmTaskInliner, fsm_task_bare0) { TEST_CORE_SV; }
// The arguments declared in the task body are its formals.
TEST(PassesTransformation_FsmTaskInliner, fsm_task_body_ports0) { TEST_CORE_SV; }
// An actual constant once the loop is unrolled substitutes like a literal,
// both at the formal's width; a signal of another width is cast (§13.5).
TEST(PassesTransformation_FsmTaskInliner, fsm_task_arg0) { TEST_CORE_SV; }
// Interface members as actuals, at the pass level: the copy-out keeps the
// whole path rather than the member's leaf name (IEEE 1800-2017 §25.3).
TEST(PassesTransformation_FsmTaskInliner, fsm_iface1) { TEST_CORE_SV; }
// A ref formal aliasing an interface member: a member is a variable, so the
// §13.5.2 net refusal cannot apply to it.
TEST(PassesTransformation_FsmTaskInliner, fsm_iface2) { TEST_CORE_SV; }
// The copy-out of a branch-local call keeps the member's whole path.
TEST(PassesTransformation_FsmTaskInliner, fsm_iface3) { TEST_CORE_SV; }

namespace
{

std::string normalized(const std::string &text)
{
    Parser::Verilog verilog;
    verilog.set_sv_mode(true);
    std::istringstream iss(text);
    if(verilog.parse(iss) || !verilog.get_source()) {
        return "parse error";
    }
    const AST::Node::Ptr source = verilog.get_source();
    if(Passes::Transformations::SubroutinePortNormalizer().run(source)) {
        return "pass error";
    }
    return Generators::VerilogGenerator().render(source);
}

} // namespace

// The arguments a task or a function declares in its body become its
// argument list, in the order of their declarations (IEEE 1800-2017 §13.3,
// §13.4): the result is the subroutine written with the list.
TEST(PassesTransformation_SubroutinePortNormalizer, body_arguments)
{
    const std::string body = "module t;\n"
                             "  task tk;\n"
                             "    input [7:0] d;\n"
                             "    output [3:0] o, p;\n"
                             "    reg [3:0] o;\n"
                             "    inout x;\n"
                             "    ref logic [1:0] r;\n"
                             "    input signed [1:0] s;\n"
                             "    integer n;\n"
                             "    o = d[3:0];\n"
                             "  endtask\n"
                             "  function [7:0] f;\n"
                             "    input [7:0] a;\n"
                             "    input integer b;\n"
                             "    f = a + b;\n"
                             "  endfunction\n"
                             "endmodule\n";
    const std::string list = "module t;\n"
                             "  task tk(input [7:0] d, output reg [3:0] o, output [3:0] p,\n"
                             "          inout x, ref logic [1:0] r, input signed [1:0] s);\n"
                             "    integer n;\n"
                             "    o = d[3:0];\n"
                             "  endtask\n"
                             "  function [7:0] f(input [7:0] a, input integer b);\n"
                             "    f = a + b;\n"
                             "  endfunction\n"
                             "endmodule\n";
    const std::string expected = normalized(list);
    ASSERT_NE(expected.find("task tk(input [7:0] d"), std::string::npos) << expected;
    EXPECT_EQ(normalized(body), expected);
    // The list form is left as it is.
    EXPECT_EQ(normalized(expected), expected);
}

// Signed when either declaration says so (IEEE 1364-2005 §12.3.3).
TEST(PassesTransformation_SubroutinePortNormalizer, signed_on_either_declaration)
{
    const std::string body = "module t;\n"
                             "  task tk;\n"
                             "    input signed [7:0] d;\n"
                             "    reg [7:0] d;\n"
                             "    output [7:0] r;\n"
                             "    reg signed [7:0] r;\n"
                             "    r = d;\n"
                             "  endtask\n"
                             "endmodule\n";
    const std::string list = "module t;\n"
                             "  task tk(input reg signed [7:0] d, output reg signed [7:0] r);\n"
                             "    r = d;\n"
                             "  endtask\n"
                             "endmodule\n";
    EXPECT_EQ(normalized(body), normalized(list));
}

// An argument type that reads a parameter of the body cannot stand in the
// list, before that parameter: the subroutine is left as written.
TEST(PassesTransformation_SubroutinePortNormalizer, body_parameter_in_type)
{
    const std::string body = "module t;\n"
                             "  function [7:0] inc;\n"
                             "    parameter W = 8;\n"
                             "    input [W-1:0] x;\n"
                             "    inc = x;\n"
                             "  endfunction\n"
                             "endmodule\n";
    const std::string out = normalized(body);
    EXPECT_NE(out.find("function [7:0] inc;"), std::string::npos) << out;
    EXPECT_NE(out.find("input [W-1:0] x;"), std::string::npos) << out;
}

// A '='-written formal with no type keyword is a local variable of the
// call-site block: it is declared with a keyword.
TEST(PassesTransformation_FsmTaskInliner, untyped_formal_local)
{
    Parser::Verilog verilog;
    verilog.set_sv_mode(true);
    std::istringstream iss("module t(input logic clk, input logic [7:0] a,\n"
                           "         output logic [7:0] y);\n"
                           "  task send;\n"
                           "    input [7:0] d;\n"
                           "    output [7:0] r;\n"
                           "    d = d + 8'd1;\n"
                           "    r = d;\n"
                           "  endtask\n"
                           "  logic [7:0] w;\n"
                           "  (* veriparse_fsm *)\n"
                           "  initial begin\n"
                           "    y <= '0;\n"
                           "    @(posedge clk);\n"
                           "    send(a, w);\n"
                           "    y <= w;\n"
                           "    @(posedge clk);\n"
                           "  end\n"
                           "endmodule\n");
    ASSERT_EQ(verilog.parse(iss), 0);
    const AST::Node::Ptr source = verilog.get_source();
    ASSERT_TRUE(source != nullptr);
    ASSERT_EQ(0, Passes::Transformations::FsmTaskInliner().run(source));
    const std::string out = Generators::VerilogGenerator().render(source);
    EXPECT_NE(out.find("logic [7:0] send_0_d;"), std::string::npos) << out;
    EXPECT_NE(out.find("logic [7:0] send_0_r;"), std::string::npos) << out;
}
