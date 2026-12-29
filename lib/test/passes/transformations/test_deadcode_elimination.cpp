// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include "../../helpers/helpers.hpp"
#include <veriparse/AST/nodes.hpp>
#include <veriparse/parser/verilog.hpp>
#include <veriparse/importers/yaml_importer.hpp>
#include <veriparse/passes/analysis/module.hpp>
#include <veriparse/passes/transformations/deadcode_elimination.hpp>
#include <gtest/gtest.h>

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
    Passes::Analysis::Module::ModulesMap modules_map;                                              \
    Passes::Analysis::Module::get_module_dictionary(source, modules_map);                          \
                                                                                                   \
    test_helpers.render_node_to_verilog_file(source, test_string + "_before.v");                   \
    test_helpers.render_node_to_dot_file(source, test_string + "_before.dot");                     \
    /* apply the transformation */                                                                 \
    Passes::Transformations::DeadcodeElimination deadcode;                                         \
    ASSERT_TRUE(modules_map.count(test_name) == 1);                                                \
    deadcode.run(modules_map[test_name]);                                                          \
    ASSERT_AST_IS_TREE(modules_map[test_name]); /* pass output must stay a proper tree */          \
    test_helpers.render_node_to_verilog_file(source, test_string + ".v");                          \
    test_helpers.render_node_to_yaml_file(source, test_string + ".yaml");                          \
    test_helpers.render_node_to_dot_file(source, test_string + ".dot");                            \
                                                                                                   \
    /* load the reference */                                                                       \
    std::string test_ref_suffix = "refs/deadcode_elimination_";                                    \
    const std::string ref_filename = test_ref_suffix + test_name;                                  \
    AST::Node::Ptr source_ref =                                                                    \
        Importers::YAMLImporter().import(test_helpers.get_yaml_filename(ref_filename).c_str());    \
    ASSERT_TRUE(source_ref != nullptr);                                                            \
                                                                                                   \
    /* Check parsed against reference */                                                           \
    ASSERT_TRUE(source_ref->is_equal(*source, false))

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
                                                                                                   \
    test_helpers.render_node_to_verilog_file(source, test_string + "_before.sv");                  \
    /* apply the transformation */                                                                 \
    Passes::Transformations::DeadcodeElimination deadcode;                                         \
    ASSERT_TRUE(modules_map.count(test_name) == 1);                                                \
    deadcode.run(modules_map[test_name]);                                                          \
    ASSERT_AST_IS_TREE(modules_map[test_name]); /* pass output must stay a proper tree */          \
    test_helpers.render_node_to_verilog_file(source, test_string + ".sv");                         \
    test_helpers.render_node_to_yaml_file(source, test_string + ".yaml");                          \
    test_helpers.render_node_to_dot_file(source, test_string + ".dot");                            \
                                                                                                   \
    /* load the reference */                                                                       \
    std::string test_ref_suffix = "refs/deadcode_elimination_";                                    \
    const std::string ref_filename = test_ref_suffix + test_name;                                  \
    AST::Node::Ptr source_ref =                                                                    \
        Importers::YAMLImporter().import(test_helpers.get_yaml_filename(ref_filename).c_str());    \
    ASSERT_TRUE(source_ref != nullptr);                                                            \
                                                                                                   \
    /* Check parsed against reference */                                                           \
    ASSERT_TRUE(source_ref->is_equal(*source, false))

TEST(PassesTransformation_Deadcode, deadcode0) { TEST_CORE; }
TEST(PassesTransformation_Deadcode, deadcode1) { TEST_CORE; }
TEST(PassesTransformation_Deadcode, deadcode2) { TEST_CORE; }
TEST(PassesTransformation_Deadcode, deadcode3) { TEST_CORE; }
TEST(PassesTransformation_Deadcode, deadcode4) { TEST_CORE; }
TEST(PassesTransformation_Deadcode, deadcode5) { TEST_CORE; }
TEST(PassesTransformation_Deadcode, deadcode6) { TEST_CORE; }
TEST(PassesTransformation_Deadcode, deadcode7) { TEST_CORE; }
TEST(PassesTransformation_Deadcode, sv_deadcode0) { TEST_CORE_SV; }
// A hierarchical write is not this module's to remove: `bus.sum` survives
// while the dead local of the same leaf name goes.
TEST(PassesTransformation_Deadcode, sv_deadcode_hier0) { TEST_CORE_SV; }
// §12.8: statements after an unconditional break/continue/return are removed; a
// conditional jump (`if (c) continue;`) leaves its siblings alone.
TEST(PassesTransformation_Deadcode, sv_deadcode_jump0) { TEST_CORE_SV; }
// A system function that writes its argument keeps its call when the value
// it returns is dead (IEEE 1800-2017 §21.3.4).
TEST(PassesTransformation_Deadcode, sv_deadcode_syscall0) { TEST_CORE_SV; }
// The variable such a call is assigned to keeps its other assignments and
// its declaration.
TEST(PassesTransformation_Deadcode, sv_deadcode_syscall1) { TEST_CORE_SV; }
