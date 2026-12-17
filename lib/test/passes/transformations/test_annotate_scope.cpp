// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include "../../helpers/helpers.hpp"
#include <veriparse/AST/nodes.hpp>
#include <veriparse/parser/verilog.hpp>
#include <veriparse/generators/verilog_generator.hpp>
#include <veriparse/importers/yaml_importer.hpp>
#include <veriparse/passes/transformations/annotate_scope.hpp>
#include <gtest/gtest.h>

#include <sstream>
#include <string>

using namespace Veriparse;

static TestHelpers test_helpers("lib/test/passes/transformations/testcases/");

#define TEST_CORE                                                                                  \
    ENABLE_LOGGER;                                                                                 \
                                                                                                   \
    /* Parse the file to transform */                                                              \
    Parser::Verilog verilog;                                                                       \
    verilog.parse(test_helpers.get_verilog_filename(test_name));                                   \
    AST::Node::Ptr source = verilog.get_source();                                                  \
    ASSERT_TRUE(source != nullptr);                                                                \
                                                                                                   \
    /* apply the transformation */                                                                 \
    test_helpers.render_node_to_verilog_file(source, test_string + "_before.v");                   \
    Passes::Transformations::AnnotateScope ad("^.*$", "prefix_$&_suffix");                         \
    ad.run(source);                                                                                \
    ASSERT_AST_IS_TREE(source); /* pass output must stay a proper tree */                          \
    test_helpers.render_node_to_verilog_file(source, test_string + ".v");                          \
    test_helpers.render_node_to_yaml_file(source, test_string + ".yaml");                          \
    test_helpers.render_node_to_dot_file(source, test_string + ".dot");                            \
                                                                                                   \
    /* load the reference */                                                                       \
    std::string test_ref_suffix = "refs/annotate_scope_";                                          \
    const std::string ref_filename = test_ref_suffix + test_name;                                  \
    AST::Node::Ptr source_ref =                                                                    \
        Importers::YAMLImporter().import(test_helpers.get_yaml_filename(ref_filename).c_str());    \
    test_helpers.render_node_to_verilog_file(source_ref, test_string + "_ref.v");                  \
    ASSERT_TRUE(source_ref != nullptr);                                                            \
                                                                                                   \
    /* Check parsed against reference */                                                           \
    ASSERT_TRUE(source_ref->is_equal(*source, false))

TEST(PassesTransformation_AnnotateScope, generate1) { TEST_CORE; }
TEST(PassesTransformation_AnnotateScope, scope0) { TEST_CORE; }

// `disable` names a block (IEEE 1800-2017 §9.6.2), or a task, which is no
// scope label here.
TEST(PassesTransformation_AnnotateScope, disable_statement)
{
    ENABLE_LOGGER;
    Parser::Verilog verilog;
    std::istringstream stream("module m(input x, output reg q);\n"
                              "  task t; disable t; endtask\n"
                              "  always @* begin : b q = 0; if (x) disable b; q = 1; end\n"
                              "endmodule\n");
    ASSERT_EQ(0, verilog.parse(stream));
    const AST::Node::Ptr source = verilog.get_source();
    ASSERT_EQ(0, Passes::Transformations::AnnotateScope("^.*$", "u_$&").run(source));
    const std::string text = Generators::VerilogGenerator().render(source);
    EXPECT_NE(text.find("begin: u_b"), std::string::npos) << text;
    EXPECT_NE(text.find("disable u_b;"), std::string::npos) << text;
    EXPECT_NE(text.find("disable t;"), std::string::npos) << text;
}
