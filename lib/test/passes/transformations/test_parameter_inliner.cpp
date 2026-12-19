// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include "../../helpers/helpers.hpp"
#include <veriparse/AST/nodes.hpp>
#include <veriparse/parser/verilog.hpp>
#include <veriparse/importers/yaml_importer.hpp>
#include <veriparse/passes/transformations/parameter_inliner.hpp>
#include <veriparse/generators/verilog_generator.hpp>
#include <gtest/gtest.h>
#include <sstream>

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
    Passes::Transformations::ParameterInliner().run(source);                                       \
    ASSERT_AST_IS_TREE(source); /* pass output must stay a proper tree */                          \
    test_helpers.render_node_to_verilog_file(source, test_string + ".v");                          \
    test_helpers.render_node_to_yaml_file(source, test_string + ".yaml");                          \
    test_helpers.render_node_to_dot_file(source, test_string + ".dot");                            \
                                                                                                   \
    /* load the reference */                                                                       \
    std::string test_ref_suffix = "refs/parameter_inliner_";                                       \
    const std::string ref_filename = test_ref_suffix + test_name;                                  \
    AST::Node::Ptr source_ref =                                                                    \
        Importers::YAMLImporter().import(test_helpers.get_yaml_filename(ref_filename).c_str());    \
    ASSERT_TRUE(source_ref != nullptr);                                                            \
                                                                                                   \
    /* Check parsed against reference */                                                           \
    ASSERT_TRUE(source_ref->is_equal(*source, false))

TEST(PassesTransformation_ParameterInliner, module1) { TEST_CORE; }
TEST(PassesTransformation_ParameterInliner, module2) { TEST_CORE; }
TEST(PassesTransformation_ParameterInliner, function1) { TEST_CORE; }
TEST(PassesTransformation_ParameterInliner, task1) { TEST_CORE; }
TEST(PassesTransformation_ParameterInliner, parameter0) { TEST_CORE; }
TEST(PassesTransformation_ParameterInliner, parameter1) { TEST_CORE; }
TEST(PassesTransformation_ParameterInliner, parameter2) { TEST_CORE; }
TEST(PassesTransformation_ParameterInliner, parameter3) { TEST_CORE; }

#define TEST_CORE_OVERLOAD(PARAMETER)                                                              \
    ENABLE_LOGGER;                                                                                 \
                                                                                                   \
    test_name = "parameter0";                                                                      \
                                                                                                   \
    /* Parse the file to transform */                                                              \
    Parser::Verilog verilog;                                                                       \
    verilog.parse(test_helpers.get_verilog_filename(test_name));                                   \
    AST::Node::Ptr source = verilog.get_source();                                                  \
    ASSERT_TRUE(source != nullptr);                                                                \
                                                                                                   \
    /* Parameter overload */                                                                       \
    auto paramlist = std::make_shared<AST::ParamArg::List>();                                      \
    auto param = std::make_shared<AST::ParamArg>(nullptr, PARAMETER);                              \
    paramlist->emplace_back(param);                                                                \
                                                                                                   \
    /* apply the transformation */                                                                 \
    test_helpers.render_node_to_verilog_file(source, test_string + "_before.v");                   \
    Passes::Transformations::ParameterInliner(paramlist).run(source);                              \
    ASSERT_AST_IS_TREE(source); /* pass output must stay a proper tree */                          \
    test_helpers.render_node_to_verilog_file(source, test_string + ".v");                          \
    test_helpers.render_node_to_yaml_file(source, test_string + ".yaml");                          \
    test_helpers.render_node_to_dot_file(source, test_string + ".dot");                            \
                                                                                                   \
    /* load the reference */                                                                       \
    std::string test_ref_suffix = "refs/parameter_inliner_";                                       \
    const std::string ref_filename = test_ref_suffix + test_info->name();                          \
    AST::Node::Ptr source_ref =                                                                    \
        Importers::YAMLImporter().import(test_helpers.get_yaml_filename(ref_filename).c_str());    \
    ASSERT_TRUE(source_ref != nullptr);                                                            \
                                                                                                   \
    /* Check parsed against reference */                                                           \
    ASSERT_TRUE(source_ref->is_equal(*source, false))

TEST(PassesTransformation_ParameterInliner, parameter0_overload0) { TEST_CORE_OVERLOAD("WIDTH"); }
TEST(PassesTransformation_ParameterInliner, parameter0_overload1)
{
    TEST_CORE_OVERLOAD("RESET_VALUE");
}

// A parameter that reads a kept real parameter is not given a size cast,
// which does not convert a real (IEEE 1800-2017 §6.24.1): it stays declared,
// and its declaration converts the value.
TEST(PassesTransformation_ParameterInliner, real_kept_parameter)
{
    ENABLE_LOGGER;
    Parser::Verilog verilog;
    verilog.set_sv_mode(true);
    std::istringstream iss("module t #(parameter real R = 1.0, parameter int W = 4,\n"
                           "           parameter logic [7:0] D = R * 2,\n"
                           "           parameter logic [7:0] E = W + 1) (output logic [7:0] o);\n"
                           "  assign o = D + E;\n"
                           "endmodule\n");
    ASSERT_EQ(verilog.parse(iss), 0);
    AST::Node::Ptr source = verilog.get_source();
    ASSERT_TRUE(source != nullptr);

    auto paramlist = std::make_shared<AST::ParamArg::List>();
    paramlist->emplace_back(std::make_shared<AST::ParamArg>(nullptr, "R"));
    paramlist->emplace_back(std::make_shared<AST::ParamArg>(nullptr, "W"));
    ASSERT_EQ(Passes::Transformations::ParameterInliner(paramlist).run(source), 0);
    const std::string text = Generators::VerilogGenerator().render(source);
    EXPECT_EQ(text.find("8'(R"), std::string::npos) << text;
    EXPECT_NE(text.find("localparam logic [7:0] D = R * 2;"), std::string::npos) << text;
    EXPECT_NE(text.find("8'(W + 1)"), std::string::npos) << text;
}
