// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include "../../helpers/helpers.hpp"

#include <veriparse/passes/transformations/branch_selection.hpp>
#include <veriparse/importers/yaml_importer.hpp>
#include <veriparse/generators/verilog_generator.hpp>
#include <veriparse/parser/verilog.hpp>
#include <veriparse/AST/nodes.hpp>

#include <gtest/gtest.h>

#include <sstream>
#include <string>

using namespace Veriparse;

static TestHelpers test_helpers("lib/test/passes/transformations/testcases/");

#define TEST_CORE                                                                                  \
    ENABLE_LOGGER;                                                                                 \
                                                                                                   \
    Parser::Verilog verilog;                                                                       \
    verilog.parse(test_helpers.get_verilog_filename(test_name));                                   \
    AST::Node::Ptr source = verilog.get_source();                                                  \
    ASSERT_TRUE(source != nullptr);                                                                \
                                                                                                   \
    /* Get all modules in the file */                                                              \
    Passes::Analysis::Module::ModulesMap modules_map;                                              \
    Passes::Analysis::Module::get_module_dictionary(source, modules_map);                          \
    ASSERT_TRUE(modules_map.count(test_name) == 1);                                                \
    const auto &module = modules_map[test_name];                                                   \
                                                                                                   \
    /* Get all functions in the file */                                                            \
    Passes::Analysis::Module::FunctionMap function_map;                                            \
    Passes::Analysis::Module::get_function_dictionary(module, function_map);                       \
                                                                                                   \
    /* apply the transformation */                                                                 \
    test_helpers.render_node_to_verilog_file(module, test_string + "_before.v");                   \
    Passes::Transformations::BranchSelection(function_map).run(module);                            \
    ASSERT_AST_IS_TREE(module); /* pass output must stay a proper tree */                          \
    test_helpers.render_node_to_verilog_file(module, test_string + ".v");                          \
    test_helpers.render_node_to_yaml_file(module, test_string + ".yaml");                          \
    test_helpers.render_node_to_dot_file(module, test_string + ".dot");                            \
                                                                                                   \
    /* load the reference */                                                                       \
    std::string test_ref_suffix = "refs/branch_selection_";                                        \
    const std::string ref_filename = test_ref_suffix + test_name;                                  \
    AST::Node::Ptr module_ref =                                                                    \
        Importers::YAMLImporter().import(test_helpers.get_yaml_filename(ref_filename).c_str());    \
    ASSERT_TRUE(module_ref != nullptr);                                                            \
                                                                                                   \
    /* Check parsed against reference */                                                           \
    ASSERT_TRUE(module_ref->is_equal(*module, false))

TEST(PassesTransformation_BranchSelection, ifstmt0) { TEST_CORE; }
TEST(PassesTransformation_BranchSelection, ifstmt1) { TEST_CORE; }
TEST(PassesTransformation_BranchSelection, ifstmt3) { TEST_CORE; }
TEST(PassesTransformation_BranchSelection, ifstmt4) { TEST_CORE; }
TEST(PassesTransformation_BranchSelection, case0) { TEST_CORE; }
TEST(PassesTransformation_BranchSelection, case1) { TEST_CORE; }
TEST(PassesTransformation_BranchSelection, case2) { TEST_CORE; }
TEST(PassesTransformation_BranchSelection, ifstmt_case0) { TEST_CORE; }

// The selected branch's block is dissolved into the enclosing scope; its own
// declarations are local to it (IEEE 1800-2017 §27.5) and are renamed after
// it so they cannot clash with a name of that scope (§27.6 for an unnamed
// block's name).
namespace
{

// Runs BranchSelection on module `t` of `text` and renders it, or returns
// an empty string.
std::string select_branches(const std::string &text)
{
    Parser::Verilog verilog;
    std::istringstream stream(text);
    if(verilog.parse(stream) != 0 || !verilog.get_source()) {
        return "";
    }
    Passes::Analysis::Module::ModulesMap modules_map;
    Passes::Analysis::Module::get_module_dictionary(verilog.get_source(), modules_map);
    if(modules_map.count("t") != 1) {
        return "";
    }
    const auto &module = modules_map["t"];
    Passes::Analysis::Module::FunctionMap function_map;
    Passes::Analysis::Module::get_function_dictionary(module, function_map);
    if(Passes::Transformations::BranchSelection(function_map).run(module) != 0) {
        return "";
    }
    return Generators::VerilogGenerator().render(module);
}

bool contains(const std::string &text, const std::string &what)
{
    return text.find(what) != std::string::npos;
}

} // namespace

TEST(PassesTransformation_BranchSelection, local_named_block)
{
    const std::string out = select_branches("module t(input a, input b, output y, output z);\n"
                                            "  wire m;\n"
                                            "  assign m = b;\n"
                                            "  generate\n"
                                            "  if (1) begin : blk\n"
                                            "    wire m;\n"
                                            "    assign m = ~a;\n"
                                            "    assign z = m;\n"
                                            "  end\n"
                                            "  endgenerate\n"
                                            "  assign y = m;\n"
                                            "endmodule\n");
    ASSERT_FALSE(out.empty());
    EXPECT_TRUE(contains(out, "wire blk__m;")) << out;
    EXPECT_TRUE(contains(out, "assign blk__m = ~a;")) << out;
    EXPECT_TRUE(contains(out, "assign z = blk__m;")) << out;
    EXPECT_TRUE(contains(out, "assign m = b;")) << out;
    EXPECT_TRUE(contains(out, "assign y = m;")) << out;
}

TEST(PassesTransformation_BranchSelection, local_unnamed_block)
{
    const std::string out = select_branches("module t(input a, output y, output z);\n"
                                            "  wire m;\n"
                                            "  generate\n"
                                            "  if (0) assign z = 1'b0;\n"
                                            "  else begin\n"
                                            "    wire m;\n"
                                            "    assign m = a;\n"
                                            "    assign z = m;\n"
                                            "  end\n"
                                            "  endgenerate\n"
                                            "  assign y = m;\n"
                                            "endmodule\n");
    ASSERT_FALSE(out.empty());
    EXPECT_TRUE(contains(out, "wire genblk1__m;")) << out;
    EXPECT_TRUE(contains(out, "assign z = genblk1__m;")) << out;
    EXPECT_TRUE(contains(out, "assign y = m;")) << out;
}

TEST(PassesTransformation_BranchSelection, local_case_block)
{
    const std::string out = select_branches("module t(input a, output z);\n"
                                            "  wire m;\n"
                                            "  generate\n"
                                            "  case (2)\n"
                                            "    1: assign z = 1'b0;\n"
                                            "    2: begin : two\n"
                                            "         wire m;\n"
                                            "         assign m = a;\n"
                                            "         assign z = m;\n"
                                            "       end\n"
                                            "  endcase\n"
                                            "  endgenerate\n"
                                            "endmodule\n");
    ASSERT_FALSE(out.empty());
    EXPECT_TRUE(contains(out, "wire two__m;")) << out;
    EXPECT_TRUE(contains(out, "assign z = two__m;")) << out;
}

// A nested scope that declares the name again keeps its own: neither its
// declaration nor the references that bind to it are renamed.
TEST(PassesTransformation_BranchSelection, local_shadowed)
{
    const std::string out = select_branches("module t(input clk, input a, output reg y);\n"
                                            "  generate\n"
                                            "  if (1) begin : blk\n"
                                            "    reg x;\n"
                                            "    always @(posedge clk) begin : inner\n"
                                            "      reg x;\n"
                                            "      x = a;\n"
                                            "      y <= x;\n"
                                            "    end\n"
                                            "    function f(input x);\n"
                                            "      f = ~x;\n"
                                            "    endfunction\n"
                                            "    always @(posedge clk) x <= f(a);\n"
                                            "  end\n"
                                            "  endgenerate\n"
                                            "endmodule\n");
    ASSERT_FALSE(out.empty());
    EXPECT_TRUE(contains(out, "reg blk__x;")) << out;
    EXPECT_TRUE(contains(out, "blk__x <= f(a);")) << out;
    EXPECT_TRUE(contains(out, "x = a;")) << out;
    EXPECT_TRUE(contains(out, "y <= x;")) << out;
    EXPECT_TRUE(contains(out, "f = ~x;")) << out;
    EXPECT_FALSE(contains(out, "blk__x = a;")) << out;
}

// A block that declares nothing renames nothing; a rename that would take
// an existing name takes a unique one instead.
TEST(PassesTransformation_BranchSelection, local_no_clash)
{
    const std::string plain = select_branches("module t(input a, output z);\n"
                                              "  generate\n"
                                              "  if (1) begin : blk\n"
                                              "    assign z = a;\n"
                                              "  end\n"
                                              "  endgenerate\n"
                                              "endmodule\n");
    ASSERT_FALSE(plain.empty());
    EXPECT_FALSE(contains(plain, "blk__")) << plain;

    const std::string taken = select_branches("module t(input a, output z);\n"
                                              "  wire blk__m;\n"
                                              "  generate\n"
                                              "  if (1) begin : blk\n"
                                              "    wire m;\n"
                                              "    assign m = a;\n"
                                              "    assign z = m;\n"
                                              "  end\n"
                                              "  endgenerate\n"
                                              "endmodule\n");
    ASSERT_FALSE(taken.empty());
    EXPECT_TRUE(contains(taken, "wire blk__m;")) << taken;
    EXPECT_TRUE(contains(taken, "wire blk__m_")) << taken; // the unique one
    EXPECT_FALSE(contains(taken, "assign z = blk__m;")) << taken;
}

// Resolving a conditional walks its parent anew, which reaches the sibling
// conditionals a second time: each block is still renamed once.
TEST(PassesTransformation_BranchSelection, local_siblings)
{
    const std::string out = select_branches("module t(input a, output y0, output y1, output y2);\n"
                                            "  generate\n"
                                            "  if (1) begin : b0\n"
                                            "    wire m0;\n"
                                            "    assign m0 = a;\n"
                                            "    assign y0 = m0;\n"
                                            "  end\n"
                                            "  if (1) begin : b1\n"
                                            "    wire m1;\n"
                                            "    assign m1 = a;\n"
                                            "    assign y1 = m1;\n"
                                            "  end\n"
                                            "  if (1) begin : b2\n"
                                            "    wire m2;\n"
                                            "    assign m2 = a;\n"
                                            "    assign y2 = m2;\n"
                                            "  end\n"
                                            "  endgenerate\n"
                                            "endmodule\n");
    ASSERT_FALSE(out.empty());
    EXPECT_TRUE(contains(out, "wire b0__m0;")) << out;
    EXPECT_TRUE(contains(out, "wire b1__m1;")) << out;
    EXPECT_TRUE(contains(out, "wire b2__m2;")) << out;
    EXPECT_FALSE(contains(out, "b1__b1__")) << out;
    EXPECT_FALSE(contains(out, "b2__b2__")) << out;
}

// A fork-join block is a scope too (§9.3.2): the name it declares again
// keeps its own binding inside it.
TEST(PassesTransformation_BranchSelection, local_fork_shadowed)
{
    const std::string out = select_branches("module t(input clk, input a, output reg y);\n"
                                            "  generate\n"
                                            "  if (1) begin : blk\n"
                                            "    reg x;\n"
                                            "    initial fork : f\n"
                                            "      reg x;\n"
                                            "      x = 1;\n"
                                            "    join\n"
                                            "    always @(posedge clk) y <= x;\n"
                                            "  end\n"
                                            "  endgenerate\n"
                                            "endmodule\n");
    ASSERT_FALSE(out.empty());
    EXPECT_TRUE(contains(out, "reg blk__x;")) << out;
    EXPECT_TRUE(contains(out, "y <= blk__x;")) << out;
    EXPECT_TRUE(contains(out, "x = 1;")) << out;
    EXPECT_FALSE(contains(out, "blk__x = 1;")) << out;
}

// A rename never takes a name declared anywhere in the module, a
// subroutine's locals included.
TEST(PassesTransformation_BranchSelection, local_taken_in_function)
{
    const std::string out = select_branches("module t(input a, output z);\n"
                                            "  function f(input i);\n"
                                            "    reg blk__m;\n"
                                            "    begin\n"
                                            "      blk__m = i;\n"
                                            "      f = blk__m;\n"
                                            "    end\n"
                                            "  endfunction\n"
                                            "  generate\n"
                                            "  if (1) begin : blk\n"
                                            "    wire m;\n"
                                            "    assign m = f(a);\n"
                                            "    assign z = m;\n"
                                            "  end\n"
                                            "  endgenerate\n"
                                            "endmodule\n");
    ASSERT_FALSE(out.empty());
    EXPECT_FALSE(contains(out, "wire blk__m;")) << out;
    EXPECT_TRUE(contains(out, "wire blk__m_")) << out;
}

// A procedural conditional's block is spliced as it is: the renaming is for
// generate blocks.
TEST(PassesTransformation_BranchSelection, procedural_untouched)
{
    const std::string out = select_branches("module t(input a, output reg y);\n"
                                            "  always @* begin\n"
                                            "    if (1) begin\n"
                                            "      integer k;\n"
                                            "      k = a;\n"
                                            "      y = k;\n"
                                            "    end\n"
                                            "  end\n"
                                            "endmodule\n");
    ASSERT_FALSE(out.empty());
    EXPECT_TRUE(contains(out, "integer k;")) << out;
    EXPECT_TRUE(contains(out, "y = k;")) << out;
    EXPECT_FALSE(contains(out, "genblk")) << out;
}
