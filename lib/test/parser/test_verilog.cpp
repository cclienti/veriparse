// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include "../helpers/helpers.hpp"
#include <veriparse/parser/verilog.hpp>
#include <veriparse/logger/logger.hpp>
#include <veriparse/generators/yaml_generator.hpp>
#include <veriparse/generators/dot_generator.hpp>
#include <veriparse/generators/verilog_generator.hpp>
#include <veriparse/importers/yaml_importer.hpp>
#include <gtest/gtest.h>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>

using namespace Veriparse;

static TestHelpers test_helpers("lib/test/parser/testcases/");

#define TEST_CORE                                                                                  \
    ENABLE_LOGGER;                                                                                 \
                                                                                                   \
    /* Parse the module */                                                                         \
    Parser::Verilog verilog;                                                                       \
    verilog.parse(test_helpers.get_verilog_filename(test_name));                                   \
    AST::Node::Ptr source = verilog.get_source();                                                  \
    ASSERT_TRUE(source != nullptr);                                                                \
    ASSERT_AST_IS_TREE(source); /* no AST node shared between two parents */                       \
    test_helpers.render_node_to_yaml_file(source, test_string + "_parsed.yaml");                   \
    test_helpers.render_node_to_dot_file(source, test_string + "_parsed.dot");                     \
                                                                                                   \
    /* Full cloning and is_equal test */                                                           \
    AST::Node::Ptr source_cloned = source->clone();                                                \
    ASSERT_TRUE(source->is_equal(source_cloned));                                                  \
    test_helpers.render_node_to_dot_file(source_cloned, test_string + "_cloned.dot");              \
    test_helpers.render_node_to_yaml_file(source_cloned, test_string + "_cloned.yaml");            \
                                                                                                   \
    /* Import the YAML reference */                                                                \
    AST::Node::Ptr source_ref =                                                                    \
        Importers::YAMLImporter().import(test_helpers.get_yaml_filename(test_name).c_str());       \
    ASSERT_TRUE(source_ref != nullptr);                                                            \
                                                                                                   \
    /* Check parsed against reference */                                                           \
    ASSERT_TRUE(source->is_equal(*source_ref, false))

#define TEST_CORE_SV                                                                               \
    ENABLE_LOGGER;                                                                                 \
                                                                                                   \
    /* Parse the module in SV mode */                                                              \
    Parser::Verilog verilog;                                                                       \
    verilog.set_sv_mode(true);                                                                     \
    verilog.parse(test_helpers.get_sv_filename(test_name));                                        \
    AST::Node::Ptr source = verilog.get_source();                                                  \
    ASSERT_TRUE(source != nullptr);                                                                \
    ASSERT_AST_IS_TREE(source); /* no AST node shared between two parents */                       \
    test_helpers.render_node_to_yaml_file(source, test_string + "_parsed.yaml");                   \
    test_helpers.render_node_to_dot_file(source, test_string + "_parsed.dot");                     \
                                                                                                   \
    /* Full cloning and is_equal test */                                                           \
    AST::Node::Ptr source_cloned = source->clone();                                                \
    ASSERT_TRUE(source->is_equal(source_cloned));                                                  \
    test_helpers.render_node_to_dot_file(source_cloned, test_string + "_cloned.dot");              \
    test_helpers.render_node_to_yaml_file(source_cloned, test_string + "_cloned.yaml");            \
                                                                                                   \
    /* Import the YAML reference */                                                                \
    AST::Node::Ptr source_ref =                                                                    \
        Importers::YAMLImporter().import(test_helpers.get_yaml_filename(test_name).c_str());       \
    ASSERT_TRUE(source_ref != nullptr);                                                            \
                                                                                                   \
    /* Check parsed against reference */                                                           \
    ASSERT_TRUE(source->is_equal(*source_ref, false))

TEST(VerilogParserTest, module0) { TEST_CORE; }
TEST(VerilogParserTest, module1) { TEST_CORE; }
TEST(VerilogParserTest, module2) { TEST_CORE; }
TEST(VerilogParserTest, module3) { TEST_CORE; }
TEST(VerilogParserTest, localparam0) { TEST_CORE; }
TEST(VerilogParserTest, parameter0) { TEST_CORE; }
TEST(VerilogParserTest, parameter1) { TEST_CORE; }
TEST(VerilogParserTest, defparam0) { TEST_CORE; }
TEST(VerilogParserTest, defparam1) { TEST_CORE; }
TEST(VerilogParserTest, defparam2) { TEST_CORE; }
TEST(VerilogParserTest, defparam3) { TEST_CORE; }
TEST(VerilogParserTest, translate_off0) { TEST_CORE; }
TEST(VerilogParserTest, translate_off1) { TEST_CORE; }
TEST(VerilogParserTest, pragma0) { TEST_CORE; }
TEST(VerilogParserTest, pragma1) { TEST_CORE; }
TEST(VerilogParserTest, pragma2) { TEST_CORE; }
TEST(VerilogParserTest, net0) { TEST_CORE; }
TEST(VerilogParserTest, net1) { TEST_CORE; }
TEST(VerilogParserTest, net2) { TEST_CORE; }
TEST(VerilogParserTest, net3) { TEST_CORE; }
TEST(VerilogParserTest, var0) { TEST_CORE; }
TEST(VerilogParserTest, var1) { TEST_CORE; }
TEST(VerilogParserTest, var2) { TEST_CORE; }
TEST(VerilogParserTest, var3) { TEST_CORE; }
TEST(VerilogParserTest, expression0) { TEST_CORE; }
TEST(VerilogParserTest, expression1) { TEST_CORE; }
TEST(VerilogParserTest, expression2) { TEST_CORE; }
TEST(VerilogParserTest, expression3) { TEST_CORE; }
TEST(VerilogParserTest, expression4) { TEST_CORE; }
TEST(VerilogParserTest, expression5) { TEST_CORE; }
TEST(VerilogParserTest, expression6) { TEST_CORE; }
TEST(VerilogParserTest, expression7) { TEST_CORE; }
TEST(VerilogParserTest, expression8) { TEST_CORE; }
TEST(VerilogParserTest, expression9) { TEST_CORE; }
TEST(VerilogParserTest, expression10) { TEST_CORE; }
TEST(VerilogParserTest, expression11) { TEST_CORE; }
TEST(VerilogParserTest, expression12) { TEST_CORE; }
TEST(VerilogParserTest, expression13) { TEST_CORE; }
TEST(VerilogParserTest, expression14) { TEST_CORE; }
TEST(VerilogParserTest, expression15) { TEST_CORE; }
TEST(VerilogParserTest, expression16) { TEST_CORE; }
TEST(VerilogParserTest, expression17) { TEST_CORE; }
TEST(VerilogParserTest, expression18) { TEST_CORE; }
TEST(VerilogParserTest, expression19) { TEST_CORE; }
TEST(VerilogParserTest, expression20) { TEST_CORE; }
TEST(VerilogParserTest, expression21) { TEST_CORE; }
TEST(VerilogParserTest, expression22) { TEST_CORE; }
TEST(VerilogParserTest, expression23) { TEST_CORE; }
TEST(VerilogParserTest, expression24) { TEST_CORE; }
TEST(VerilogParserTest, expression25) { TEST_CORE; }
TEST(VerilogParserTest, expression26) { TEST_CORE; }
TEST(VerilogParserTest, expression27) { TEST_CORE; }
TEST(VerilogParserTest, expression28) { TEST_CORE; }
TEST(VerilogParserTest, expression29) { TEST_CORE; }
TEST(VerilogParserTest, expression30) { TEST_CORE; }
TEST(VerilogParserTest, expression31) { TEST_CORE; }
TEST(VerilogParserTest, expression32) { TEST_CORE; }
TEST(VerilogParserTest, expression33) { TEST_CORE; }
TEST(VerilogParserTest, expression34) { TEST_CORE; }
TEST(VerilogParserTest, expression35) { TEST_CORE; }
TEST(VerilogParserTest, expression36) { TEST_CORE; }
TEST(VerilogParserTest, expression37) { TEST_CORE; }
TEST(VerilogParserTest, expression38) { TEST_CORE; }
TEST(VerilogParserTest, expression39) { TEST_CORE; }
TEST(VerilogParserTest, expression40) { TEST_CORE; }
TEST(VerilogParserTest, expression41) { TEST_CORE; }
TEST(VerilogParserTest, expression42) { TEST_CORE; }
TEST(VerilogParserTest, expression43) { TEST_CORE; }
TEST(VerilogParserTest, expression44) { TEST_CORE; }
TEST(VerilogParserTest, expression45) { TEST_CORE; }
TEST(VerilogParserTest, expression46) { TEST_CORE; }
TEST(VerilogParserTest, expression47) { TEST_CORE; }
TEST(VerilogParserTest, intconst0) { TEST_CORE; }
TEST(VerilogParserTest, intconst1) { TEST_CORE; }
TEST(VerilogParserTest, intconst2) { TEST_CORE; }
TEST(VerilogParserTest, intconst3) { TEST_CORE; }
TEST(VerilogParserTest, intconst4) { TEST_CORE; }
TEST(VerilogParserTest, intconst5) { TEST_CORE; }
TEST(VerilogParserTest, intconst6) { TEST_CORE; }
TEST(VerilogParserTest, intconst7) { TEST_CORE; }
TEST(VerilogParserTest, intconst8) { TEST_CORE; }
TEST(VerilogParserTest, intconst9) { TEST_CORE; }
TEST(VerilogParserTest, realconst0) { TEST_CORE; }
TEST(VerilogParserTest, realconst1) { TEST_CORE; }
TEST(VerilogParserTest, realconst2) { TEST_CORE; }
TEST(VerilogParserTest, realconst3) { TEST_CORE; }
TEST(VerilogParserTest, stringconst0) { TEST_CORE; }
TEST(VerilogParserTest, stringconst1) { TEST_CORE; }
TEST(VerilogParserTest, stringconst2) { TEST_CORE; }
TEST(VerilogParserTest, always0) { TEST_CORE; }
TEST(VerilogParserTest, always1) { TEST_CORE; }
TEST(VerilogParserTest, always2) { TEST_CORE; }
TEST(VerilogParserTest, always3) { TEST_CORE; }
TEST(VerilogParserTest, always4) { TEST_CORE; }
TEST(VerilogParserTest, always5) { TEST_CORE; }
TEST(VerilogParserTest, always6) { TEST_CORE; }
TEST(VerilogParserTest, cond0) { TEST_CORE; }
// A conditional expression as an operand keeps its parentheses.
TEST(VerilogParserTest, cond_operand0) { TEST_CORE; }
TEST(VerilogParserTest, if0) { TEST_CORE; }
TEST(VerilogParserTest, if1) { TEST_CORE; }
TEST(VerilogParserTest, if2) { TEST_CORE; }
TEST(VerilogParserTest, if3) { TEST_CORE; }
TEST(VerilogParserTest, if4) { TEST_CORE; }
TEST(VerilogParserTest, case0) { TEST_CORE; }
TEST(VerilogParserTest, case1) { TEST_CORE; }
TEST(VerilogParserTest, casex0) { TEST_CORE; }
TEST(VerilogParserTest, casez0) { TEST_CORE; }
TEST(VerilogParserTest, for0) { TEST_CORE; }
TEST(VerilogParserTest, for1) { TEST_CORE; }
TEST(VerilogParserTest, while0) { TEST_CORE; }
TEST(VerilogParserTest, while1) { TEST_CORE; }
TEST(VerilogParserTest, event0) { TEST_CORE; }
TEST(VerilogParserTest, event1) { TEST_CORE; }
TEST(VerilogParserTest, wait0) { TEST_CORE; }
TEST(VerilogParserTest, wait1) { TEST_CORE; }
TEST(VerilogParserTest, forever0) { TEST_CORE; }
TEST(VerilogParserTest, forever1) { TEST_CORE; }
TEST(VerilogParserTest, initial0) { TEST_CORE; }
TEST(VerilogParserTest, initial1) { TEST_CORE; }
TEST(VerilogParserTest, block0) { TEST_CORE; }
TEST(VerilogParserTest, block1) { TEST_CORE; }
TEST(VerilogParserTest, block2) { TEST_CORE; }
TEST(VerilogParserTest, namedblock0) { TEST_CORE; }
TEST(VerilogParserTest, fork0) { TEST_CORE; }
TEST(VerilogParserTest, assignment0) { TEST_CORE; }
TEST(VerilogParserTest, assignment1) { TEST_CORE; }
TEST(VerilogParserTest, disable0) { TEST_CORE; }
TEST(VerilogParserTest, function0) { TEST_CORE; }
TEST(VerilogParserTest, function1) { TEST_CORE; }
TEST(VerilogParserTest, function2) { TEST_CORE; }
TEST(VerilogParserTest, function3) { TEST_CORE; }
TEST(VerilogParserTest, functioncall0) { TEST_CORE; }
TEST(VerilogParserTest, task0) { TEST_CORE; }
TEST(VerilogParserTest, task1) { TEST_CORE; }
TEST(VerilogParserTest, task2) { TEST_CORE; }
// The one statement of a task is any statement (IEEE 1364-2005 A.2.7).
TEST(VerilogParserTest, task_body0) { TEST_CORE; }
TEST(VerilogParserTest, empty_subprogram0) { TEST_CORE; }
TEST(VerilogParserTest, taskcall0) { TEST_CORE; }
TEST(VerilogParserTest, taskcall1) { TEST_CORE; }
TEST(VerilogParserTest, hier_call0) { TEST_CORE; }
TEST(VerilogParserTest, systemcall0) { TEST_CORE; }
TEST(VerilogParserTest, instance0) { TEST_CORE; }
TEST(VerilogParserTest, instance1) { TEST_CORE; }
TEST(VerilogParserTest, instance2) { TEST_CORE; }
TEST(VerilogParserTest, instance3) { TEST_CORE; }
TEST(VerilogParserTest, instance4) { TEST_CORE; }
TEST(VerilogParserTest, instance5) { TEST_CORE; }
TEST(VerilogParserTest, instance6) { TEST_CORE; }
TEST(VerilogParserTest, instance7) { TEST_CORE; }
TEST(VerilogParserTest, instance8) { TEST_CORE; }
TEST(VerilogParserTest, instance9) { TEST_CORE; }
TEST(VerilogParserTest, generate0) { TEST_CORE; }
TEST(VerilogParserTest, generate1) { TEST_CORE; }
TEST(VerilogParserTest, generate2) { TEST_CORE; }
TEST(VerilogParserTest, generate3) { TEST_CORE; }
TEST(VerilogParserTest, generate4) { TEST_CORE; }
TEST(VerilogParserTest, width0) { TEST_CORE; }
TEST(VerilogParserTest, width1) { TEST_CORE; }
TEST(VerilogParserTest, bidir0) { TEST_CORE; }

// Preprocessor directives test
TEST(VerilogParserTest, vpp_line0) { TEST_CORE; }
TEST(VerilogParserTest, vpp_default_nettype0) { TEST_CORE; }
TEST(VerilogParserTest, vpp_default_nettype1) { TEST_CORE; }
TEST(VerilogParserTest, vpp_default_nettype2) { TEST_CORE; }
TEST(VerilogParserTest, vpp_default_nettype3) { TEST_CORE; }
TEST(VerilogParserTest, vpp_default_nettype4) { TEST_CORE; }
TEST(VerilogParserTest, vpp_default_nettype10) { TEST_CORE; }
TEST(VerilogParserTest, vpp_default_nettype8) { TEST_CORE; } // trireg
TEST(VerilogParserTest, vpp_default_nettype9) { TEST_CORE; } // wand

// reg/integer/real are NOT valid `default_nettype` values (IEEE 1364-2005 §19.2;
// the old INTEGER/REAL/REG enum was dropped, ADR-0001 §9.6). The scanner rejects
// them — the parse fails rather than silently treating them as `none`.
// (testcases 5/6/7 are `default_nettype reg|real|integer`.)
TEST(VerilogParserErrorTest, vpp_default_nettype_reg)
{
    ENABLE_LOGGER;
    Parser::Verilog verilog;
    ASSERT_NE(verilog.parse(test_helpers.get_verilog_filename("vpp_default_nettype5")), 0);
}
TEST(VerilogParserErrorTest, vpp_default_nettype_real)
{
    ENABLE_LOGGER;
    Parser::Verilog verilog;
    ASSERT_NE(verilog.parse(test_helpers.get_verilog_filename("vpp_default_nettype6")), 0);
}
TEST(VerilogParserErrorTest, vpp_default_nettype_integer)
{
    ENABLE_LOGGER;
    Parser::Verilog verilog;
    ASSERT_NE(verilog.parse(test_helpers.get_verilog_filename("vpp_default_nettype7")), 0);
}

// SystemVerilog tests
TEST(VerilogParserTest, sv_logic0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_always_ff0) { TEST_CORE_SV; }
// Conditional event control (IEEE 1800-2017 §9.4.2.3): the `iff` qualifier
// binds to its event term (Annex A.6.5), so in a multi-term list only the
// qualified Sens carries a condition.
TEST(VerilogParserTest, sv_iff0) { TEST_CORE_SV; }
// The edge-less form: A.6.5 makes the edge identifier optional, so a level
// term takes the qualifier too — inside a parenthesized event expression.
TEST(VerilogParserTest, sv_iff1) { TEST_CORE_SV; }
// `iff` is not a Verilog-2005 keyword: in non-SV mode it stays an identifier.
TEST(VerilogParserTest, iff_ident0) { TEST_CORE; }
TEST(VerilogParserTest, sv_always_comb0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_always_latch0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_case0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_case1) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_param0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_for0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_pragma0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_generate0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_deadcode0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_io_normalizer0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_variable_folding0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_package0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_package_lifetime0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_package_empty0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_interface0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_interface1) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_interface_lifetime0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_interface_empty0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_modport0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_modport1) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_interface_port0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_interface_port1) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_interface_port2) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_interface_port_array0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_virtual_iface0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_interface_inst0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_import0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_import1) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_import_header0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_scoped_ref0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_typedef_alias0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_typedef_chain0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_typedef_struct0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_typedef_struct1) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_typedef_enum0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_typedef_enum1) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_typedef_enum2) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_data_type_scalar0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_data_type_aggregate0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_data_type_named0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_data_type_member0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_data_type_funcbody0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_data_type_typedef0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_struct_multiname0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_signing0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_port_types0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_ansi_ports0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_op_assign0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_assign_pattern0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_cast0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_cast1) { TEST_CORE_SV; }
// Size cast sized by a constant (system) function call (A.8.4).
TEST(VerilogParserTest, sv_cast2) { TEST_CORE_SV; }
// The null statement wherever a statement_or_null is taken (A.6.4).
TEST(VerilogParserTest, sv_null_stmt0) { TEST_CORE_SV; }
// Immediate assertions, simple and deferred (ADR-0023).
TEST(VerilogParserTest, sv_assert0) { TEST_CORE_SV; }
// An assertion as the whole body of a function and of a task (A.2.6, A.2.7).
TEST(VerilogParserTest, sv_assert_subroutine0) { TEST_CORE_SV; }
// Any statement directly in a task or function body (A.2.6, A.2.7).
TEST(VerilogParserTest, sv_subroutine_body0) { TEST_CORE_SV; }
// A loop variable declared in the for header (ADR-0024).
TEST(VerilogParserTest, sv_for_decl0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_data_type_net0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_data_type_funcret0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_data_type_port0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_data_type_funcport0) { TEST_CORE_SV; }

// [const] [var] data declaration qualifiers, with explicit and implicit
// (ImplicitType) data types, wrapped in DataModifier (IEEE 1800-2017 §6.8).
TEST(VerilogParserTest, sv_var0) { TEST_CORE_SV; }

// [lifetime] qualifier (static/automatic) on a data declaration, stacking with
// const/var, carried by DataModifier.lifetime (IEEE 1800-2017 §6.21).
TEST(VerilogParserTest, sv_lifetime0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_lifetime1) { TEST_CORE_SV; }

// [const][var] on named/scoped types (CustomTypeVar in a DataModifier) plus the
// factored implicit branch (`var g, h`, `var i [2:0]`).
TEST(VerilogParserTest, sv_var_named0) { TEST_CORE_SV; }

// Parser-local semantic checks on data declaration qualifiers (IEEE 1800-2017
// 6.8): an omitted data type requires `var`, and `const` requires an
// initializer. These are locally decidable, so the parser rejects them
// (error -> exit(1)) rather than deferring to an analysis pass.
TEST(VerilogParserErrorTest, sv_implicit_requires_var)
{
    ENABLE_LOGGER;
    Parser::Verilog verilog;
    verilog.set_sv_mode(true);
    ASSERT_EXIT(verilog.parse(test_helpers.get_sv_filename("sv_err_implicit_no_var0")),
                ::testing::ExitedWithCode(1), "requires the 'var' keyword");
}

TEST(VerilogParserErrorTest, sv_const_requires_initializer)
{
    ENABLE_LOGGER;
    Parser::Verilog verilog;
    verilog.set_sv_mode(true);
    ASSERT_EXIT(verilog.parse(test_helpers.get_sv_filename("sv_err_const_no_init0")),
                ::testing::ExitedWithCode(1), "'const' variable shall have an initializer");
}

TEST(VerilogParserErrorTest, sv_const_named_requires_initializer)
{
    ENABLE_LOGGER;
    Parser::Verilog verilog;
    verilog.set_sv_mode(true);
    ASSERT_EXIT(verilog.parse(test_helpers.get_sv_filename("sv_err_const_named_no_init0")),
                ::testing::ExitedWithCode(1), "'const' variable shall have an initializer");
}

// A packed dimension admits only a range `[msb:lsb]` (or unsized `[]`), never the
// single-size `[N]` form (IEEE 1800-2017 7.4.1, ADR-0001 §3.8). The `[N]` after a
// named type (`var my_t [4] x`) is captured via `lengths`, which also accepts
// `[N]`; the parser rejects it rather than building an illegal packed dim.
TEST(VerilogParserErrorTest, sv_packed_dim_rejects_size)
{
    ENABLE_LOGGER;
    Parser::Verilog verilog;
    verilog.set_sv_mode(true);
    ASSERT_EXIT(verilog.parse(test_helpers.get_sv_filename("sv_err_packed_size_dim0")),
                ::testing::ExitedWithCode(1), "packed dimension shall be a range");
}

// A task/function argument cannot carry unpacked dimensions (`pair_t a [2]`):
// the shared portname grammar admits them, but arrays of subroutine arguments
// are not modelled, so the parser rejects them rather than silently dropping
// the argument (IEEE 1800-2017 13.3, ADR-0008 §5).
TEST(VerilogParserErrorTest, sv_tf_arg_dims)
{
    ENABLE_LOGGER;
    Parser::Verilog verilog;
    verilog.set_sv_mode(true);
    ASSERT_EXIT(verilog.parse(test_helpers.get_sv_filename("sv_tf_arg_dims_err0")),
                ::testing::ExitedWithCode(1),
                "unpacked dimensions are not supported on task/function arguments");
}

// Focused multi-name node-sharing case (bit a,b + named e,f + inherited ports
// p,q). The no-node-sharing tree invariant is now checked by TEST_CORE/
// TEST_CORE_SV for *every* testcase; this just keeps a dedicated case for it.
TEST(VerilogParserTest, sv_data_type_multiname0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_scoped_type0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_unit_scope0) { TEST_CORE_SV; }
// Compilation-unit-scope typedefs, interleaved with imports and a module
// (IEEE 1800-2017 §26.3, ADR-0009 §6).
TEST(VerilogParserTest, sv_unit_typedef0) { TEST_CORE_SV; }
// Array typedefs (`typedef T name [dims]`, unpacked dims on the Typedef) and
// forward typedefs (bare + enum/struct/union kind hints), A.2.1.3.
TEST(VerilogParserTest, sv_typedef_dims0) { TEST_CORE_SV; }
// Local typedefs in function/task bodies (A.2.7 tf_item_declaration).
TEST(VerilogParserTest, sv_tf_typedef0) { TEST_CORE_SV; }
// Type parameters (ADR-0010): header/body formals, keyword and identifier
// and ordered actuals (§6.20.3, §23.10).
TEST(VerilogParserTest, sv_type_param0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_scoped_call0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_scoped_taskcall0) { TEST_CORE_SV; }
// Hierarchical subroutine calls (ADR-0015): tf_call via a dot path
// (IEEE 1800-2017 §A.8.2), statement and expression positions.
TEST(VerilogParserTest, sv_hier_taskcall0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_hier_funccall0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_typed_port0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_port_signing0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_func_void0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_enum_range0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_size_cast0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_type_op0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_user_types0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_jump0) { TEST_CORE_SV; }
TEST(VerilogParserTest, sv_var_port0) { TEST_CORE_SV; }

// `timescale (ADR-0016): each design element carries the directive in
// effect at its keyword, normalized, and the generator writes it back.
namespace
{

struct ParsedDesign
{
    int rc = 1;
    std::vector<AST::Module::Ptr> modules;
    std::vector<AST::Interface::Ptr> interfaces;
};

ParsedDesign parse_design(const std::string &text, bool sv_mode = false)
{
    ParsedDesign design;
    Parser::Verilog verilog;
    verilog.set_sv_mode(sv_mode);
    std::istringstream stream(text);
    design.rc = verilog.parse(stream);
    const auto source = AST::cast_to<AST::Source>(verilog.get_source());
    if(design.rc != 0 || !source || !source->get_description()) {
        design.rc = design.rc ? design.rc : 1;
        return design;
    }
    for(const auto &node : *source->get_description()->get_definitions()) {
        if(node->is_node_type(AST::NodeType::Module)) {
            design.modules.push_back(AST::cast_to<AST::Module>(node));
        } else if(node->is_node_type(AST::NodeType::Interface)) {
            design.interfaces.push_back(AST::cast_to<AST::Interface>(node));
        }
    }
    return design;
}

} // namespace

TEST(VerilogParserTimescale, normalized)
{
    const auto design = parse_design("`timescale 1ns/100ps\nmodule a; endmodule\n");
    ASSERT_EQ(design.rc, 0);
    ASSERT_EQ(design.modules.size(), 1u);
    EXPECT_EQ(design.modules[0]->get_timescale(), "1 ns / 100 ps");
}

TEST(VerilogParserTimescale, trailing_comment)
{
    const auto design =
        parse_design("`timescale 10 us / 1 ns // board clock\nmodule a; endmodule\n");
    ASSERT_EQ(design.rc, 0);
    ASSERT_EQ(design.modules.size(), 1u);
    EXPECT_EQ(design.modules[0]->get_timescale(), "10 us / 1 ns");
}

// Each module takes the directive in effect at its keyword: none before
// the first, and a directive right after an endmodule belongs to the
// next module, not to the one the parser reduces once it has read it.
TEST(VerilogParserTimescale, per_module)
{
    const auto design = parse_design("module a; endmodule\n"
                                     "`timescale 10 ps / 1 ps\n"
                                     "module b; endmodule\n"
                                     "`timescale 1 us / 1 ns\n"
                                     "module c; endmodule\n");
    ASSERT_EQ(design.rc, 0);
    ASSERT_EQ(design.modules.size(), 3u);
    EXPECT_EQ(design.modules[0]->get_timescale(), "");
    EXPECT_EQ(design.modules[1]->get_timescale(), "10 ps / 1 ps");
    EXPECT_EQ(design.modules[2]->get_timescale(), "1 us / 1 ns");
}

// IEEE 1800-2017 §22.3: `resetall returns `timescale and `default_nettype
// to their defaults for the design elements that follow.
TEST(VerilogParserTimescale, resetall)
{
    const auto design = parse_design("`timescale 1 ns / 1 ps\n"
                                     "`default_nettype none\n"
                                     "module a; endmodule\n"
                                     "`resetall\n"
                                     "module b; endmodule\n");
    ASSERT_EQ(design.rc, 0);
    ASSERT_EQ(design.modules.size(), 2u);
    EXPECT_EQ(design.modules[0]->get_timescale(), "1 ns / 1 ps");
    EXPECT_EQ(design.modules[0]->get_default_nettype(), AST::Module::Default_nettypeEnum::NONE);
    EXPECT_EQ(design.modules[1]->get_timescale(), "");
    EXPECT_EQ(design.modules[1]->get_default_nettype(), AST::Module::Default_nettypeEnum::WIRE);
}

TEST(VerilogParserTimescale, interface)
{
    const auto design =
        parse_design("`timescale 1 ns / 10 ps\ninterface i; endinterface\n", /*sv_mode*/ true);
    ASSERT_EQ(design.rc, 0);
    ASSERT_EQ(design.interfaces.size(), 1u);
    EXPECT_EQ(design.interfaces[0]->get_timescale(), "1 ns / 10 ps");
}

// §22.7: the magnitude is 1, 10 or 100 and both unit and precision are
// required; anything else is refused rather than carried to the output.
TEST(VerilogParserTimescale, invalid)
{
    ENABLE_LOGGER;
    EXPECT_NE(parse_design("`timescale 3 ns / 1 ps\nmodule a; endmodule\n").rc, 0);
    EXPECT_NE(parse_design("`timescale 1 ns\nmodule a; endmodule\n").rc, 0);
    EXPECT_NE(parse_design("`timescale 1 ns / 1 xs\nmodule a; endmodule\n").rc, 0);
}

// The generator writes the directive before the element that carries
// one, and nothing before one that does not.
TEST(VerilogParserTimescale, generated)
{
    const auto design = parse_design("module a; endmodule\n"
                                     "`timescale 1 ns / 100 ps\n"
                                     "module b; endmodule\n");
    ASSERT_EQ(design.rc, 0);
    ASSERT_EQ(design.modules.size(), 2u);
    Generators::VerilogGenerator generator;
    const std::string a = generator.render(design.modules[0]);
    const std::string b = generator.render(design.modules[1]);
    EXPECT_EQ(a.rfind("module a", 0), 0u) << a;
    EXPECT_EQ(b.rfind("`timescale 1 ns / 100 ps\n\nmodule b", 0), 0u) << b;
}

// A directive inside a body applies to the elements that follow, not to
// the one it sits in: the value is taken at the keyword, not when the
// parser reduces the element at its end keyword.
TEST(VerilogParserTimescale, inside_body)
{
    const auto design = parse_design("`timescale 1 ns / 1 ps\n"
                                     "module a;\n"
                                     "`timescale 1 us / 1 ns\n"
                                     "endmodule\n"
                                     "module b; endmodule\n");
    ASSERT_EQ(design.rc, 0);
    ASSERT_EQ(design.modules.size(), 2u);
    EXPECT_EQ(design.modules[0]->get_timescale(), "1 ns / 1 ps");
    EXPECT_EQ(design.modules[1]->get_timescale(), "1 us / 1 ns");
}

// `endinterface` takes an optional `: label`, so the parser scans past it
// -- into the next element's directives and keyword -- before it reduces
// the interface: the interface keeps its own directive state regardless.
TEST(VerilogParserTimescale, interface_then_element)
{
    const auto design = parse_design("`timescale 1 ns / 1 ps\n"
                                     "`default_nettype none\n"
                                     "interface i; endinterface\n"
                                     "`resetall\n"
                                     "`timescale 1 us / 1 ns\n"
                                     "module m; endmodule\n"
                                     "`timescale 10 ns / 1 ns\n"
                                     "interface j; endinterface : j\n"
                                     "`timescale 100 ps / 1 ps\n"
                                     "interface k; endinterface\n",
                                     /*sv_mode*/ true);
    ASSERT_EQ(design.rc, 0);
    ASSERT_EQ(design.interfaces.size(), 3u);
    ASSERT_EQ(design.modules.size(), 1u);
    EXPECT_EQ(design.interfaces[0]->get_timescale(), "1 ns / 1 ps");
    EXPECT_EQ(design.interfaces[0]->get_default_nettype(),
              AST::Interface::Default_nettypeEnum::NONE);
    EXPECT_EQ(design.modules[0]->get_timescale(), "1 us / 1 ns");
    EXPECT_EQ(design.modules[0]->get_default_nettype(), AST::Module::Default_nettypeEnum::WIRE);
    EXPECT_EQ(design.interfaces[1]->get_timescale(), "10 ns / 1 ns");
    EXPECT_EQ(design.interfaces[2]->get_timescale(), "100 ps / 1 ps");
}

// A block comment is whitespace (§5.4) on the directive line too.
TEST(VerilogParserTimescale, block_comment)
{
    const auto design = parse_design("`timescale 1ns/1ps /* c */\n"
                                     "module a; endmodule\n"
                                     "`timescale /* u */ 10 us /* p */ / 1 ns /* a\n"
                                     "   b */\n"
                                     "module b; endmodule\n");
    ASSERT_EQ(design.rc, 0);
    ASSERT_EQ(design.modules.size(), 2u);
    EXPECT_EQ(design.modules[0]->get_timescale(), "1 ns / 1 ps");
    EXPECT_EQ(design.modules[1]->get_timescale(), "10 us / 1 ns");
    EXPECT_EQ(design.modules[1]->get_line(), 5);
}

// Whitespace separates a magnitude from its unit, never splits either.
TEST(VerilogParserTimescale, split_fields)
{
    ENABLE_LOGGER;
    EXPECT_NE(parse_design("`timescale 1 0 ns / 1 ps\nmodule a; endmodule\n").rc, 0);
    EXPECT_NE(parse_design("`timescale 1 n s/1ps\nmodule a; endmodule\n").rc, 0);
    EXPECT_NE(parse_design("`timescale 1ns/1ps /* open\nmodule a; endmodule\n").rc, 0);
    const auto design = parse_design("`timescale 100ns / 1 ps\nmodule a; endmodule\n");
    ASSERT_EQ(design.rc, 0);
    EXPECT_EQ(design.modules[0]->get_timescale(), "100 ns / 1 ps");
}

// A directive on the last line, with no newline after it, is checked too.
TEST(VerilogParserTimescale, at_end_of_file)
{
    ENABLE_LOGGER;
    EXPECT_NE(parse_design("module a; endmodule\n`timescale 3ns/1ps").rc, 0);
    EXPECT_EQ(parse_design("module a; endmodule\n`timescale 1ns/1ps").rc, 0);
}

// IEEE 1800-2017 §27.3: a generate region is optional and makes no
// semantic difference. A construct written outside one parses to the
// same design as the construct inside one.
namespace
{

// The design `body` declares inside `module t`, rendered: once as written,
// once with the body wrapped in a generate region.
struct RegionPair
{
    int bare_rc = 1;
    int region_rc = 1;
    std::string bare;
    std::string region;
};

RegionPair parse_with_and_without_region(const std::string &header, const std::string &body,
                                         bool sv_mode)
{
    RegionPair pair;
    const auto render = [&](const std::string &text, int &rc, std::string &out) {
        const auto design = parse_design(text, sv_mode);
        rc = design.rc;
        if(rc == 0 && design.modules.size() == 1) {
            out = Generators::VerilogGenerator().render(design.modules[0]);
        }
    };
    render(header + body + "endmodule\n", pair.bare_rc, pair.bare);
    render(header + "generate\n" + body + "endgenerate\n" + "endmodule\n", pair.region_rc,
           pair.region);
    return pair;
}

} // namespace

// A character no scanner rule matches fails the parse with its line, instead
// of being echoed to stdout and dropped by flex's default rule. Lexer errors
// are reported at the line they are on.
namespace
{

// parse_design(), with the log records and the stdout it produces.
ParsedDesign parse_design_logged(const std::string &text, std::string &log, std::string &out,
                                 bool sv_mode = false)
{
    auto oss = std::make_shared<std::ostringstream>();
    Logger::remove_all_sinks();
    Logger::add_stream_sink(oss);
    testing::internal::CaptureStdout();
    ParsedDesign design = parse_design(text, sv_mode);
    out = testing::internal::GetCapturedStdout();
    Logger::flush();
    Logger::remove_all_sinks();
    log = oss->str();
    return design;
}

} // namespace

TEST(VerilogParserScanner, unexpected_character)
{
    std::string log, out;
    const auto design = parse_design_logged("module m;\n"
                                            "  initial $display(\"a\"); `\n"
                                            "endmodule\n",
                                            log, out);
    EXPECT_NE(design.rc, 0);
    EXPECT_NE(log.find("line 2, unexpected character '`'"), std::string::npos) << log;
    EXPECT_EQ(out, "");
}

TEST(VerilogParserScanner, unexpected_control_character)
{
    std::string log, out;
    const auto design = parse_design_logged("module m;\n\n  wire a\x01;\nendmodule\n", log, out);
    EXPECT_NE(design.rc, 0);
    EXPECT_NE(log.find("line 3, unexpected character 0x01"), std::string::npos) << log;
    EXPECT_EQ(out, "");
}

TEST(VerilogParserScanner, timescale_error_line)
{
    std::string log, out;
    const auto design = parse_design_logged("module a; endmodule\n"
                                            "\n"
                                            "`timescale 3ns/1ps\n"
                                            "module b; endmodule\n",
                                            log, out);
    EXPECT_NE(design.rc, 0);
    EXPECT_NE(log.find("line 3, invalid timescale"), std::string::npos) << log;
}

// Unbased unsized literals (IEEE 1800-2017 §5.7.1): each of '0 '1 'x 'z, in
// either case, is one UnbasedUnsizedConst written back as it was, never a
// decimal number with its apostrophe dropped.
TEST(VerilogParserScanner, unbased_unsized)
{
    const auto design = parse_design("module m(output logic [7:0] a, b, c, d, e, f);\n"
                                     "  assign a = '0;\n"
                                     "  assign b = '1;\n"
                                     "  assign c = 'x;\n"
                                     "  assign d = 'X;\n"
                                     "  assign e = 'z;\n"
                                     "  assign f = 'Z ^ ~'1;\n"
                                     "endmodule\n",
                                     /*sv_mode*/ true);
    ASSERT_EQ(design.rc, 0);
    ASSERT_EQ(design.modules.size(), 1u);
    const auto out = Generators::VerilogGenerator().render(design.modules[0]);
    EXPECT_NE(out.find("assign a = '0;"), std::string::npos) << out;
    EXPECT_NE(out.find("assign b = '1;"), std::string::npos) << out;
    EXPECT_NE(out.find("assign c = 'x;"), std::string::npos) << out;
    EXPECT_NE(out.find("assign d = 'x;"), std::string::npos) << out;
    EXPECT_NE(out.find("assign e = 'z;"), std::string::npos) << out;
    EXPECT_NE(out.find("assign f = 'z ^ ~'1;"), std::string::npos) << out;
}

// Verilog-1364 has no unbased unsized literal: the apostrophe is a character
// no rule matches, and the parse fails at its line.
TEST(VerilogParserScanner, unbased_unsized_verilog_mode)
{
    std::string log, out;
    const auto design = parse_design_logged("module m(output [7:0] a);\n"
                                            "  assign a = '1;\n"
                                            "endmodule\n",
                                            log, out);
    EXPECT_NE(design.rc, 0);
    EXPECT_NE(log.find("line 2, unexpected character '''"), std::string::npos) << log;
    EXPECT_TRUE(out.empty()) << out;
}

// No white space after the apostrophe (A.8.7, footnote 48): the lone
// apostrophe is a character no rule matches.
TEST(VerilogParserScanner, unbased_unsized_white_space)
{
    std::string log, out;
    const auto design = parse_design_logged("module m(output logic [7:0] a);\n"
                                            "  assign a = ' 1;\n"
                                            "endmodule\n",
                                            log, out, /*sv_mode*/ true);
    EXPECT_NE(design.rc, 0);
    EXPECT_NE(log.find("line 2, unexpected character '''"), std::string::npos) << log;
}

// A form feed is white space (IEEE 1800-2017 §5.3, IEEE 1364-2005 §3.2),
// also where it ends an escaped identifier (§5.6.1).
TEST(VerilogParserScanner, form_feed)
{
    std::string log, out;
    const auto design = parse_design_logged("module m(output y);\n"
                                            "\f\n"
                                            "  wire \\w$1 \f;\n"
                                            "  assign y = \\w$1 ;\n"
                                            "endmodule\n",
                                            log, out);
    EXPECT_EQ(design.rc, 0) << log;
}

// A UTF-8 byte order mark in front of the source is not source text.
TEST(VerilogParserScanner, utf8_bom)
{
    std::string log, out;
    const auto design = parse_design_logged("\xEF\xBB\xBF"
                                            "module m; endmodule\n",
                                            log, out);
    EXPECT_EQ(design.rc, 0) << log;
    EXPECT_EQ(design.modules.size(), 1u);
}

TEST(VerilogParserGenerate, bare_for)
{
    const auto pair =
        parse_with_and_without_region("module t(input [3:0] a, output [3:0] y);\n", // header
                                      "  for (genvar i = 0; i < 4; i++) begin : gb\n"
                                      "    assign y[i] = ~a[i];\n"
                                      "  end\n",
                                      /*sv_mode*/ true);
    ASSERT_EQ(pair.bare_rc, 0);
    ASSERT_EQ(pair.region_rc, 0);
    EXPECT_EQ(pair.bare, pair.region);
}

TEST(VerilogParserGenerate, bare_if_else)
{
    const auto pair =
        parse_with_and_without_region("module t #(parameter P = 1) (input a, output y);\n",
                                      "  if (P) begin : on\n"
                                      "    assign y = a;\n"
                                      "  end else\n"
                                      "    assign y = ~a;\n",
                                      /*sv_mode*/ false);
    ASSERT_EQ(pair.bare_rc, 0);
    ASSERT_EQ(pair.region_rc, 0);
    EXPECT_EQ(pair.bare, pair.region);
}

TEST(VerilogParserGenerate, bare_case)
{
    const auto pair =
        parse_with_and_without_region("module t #(parameter P = 1) (input a, output y);\n",
                                      "  case (P)\n"
                                      "    0: assign y = 1'b0;\n"
                                      "    1: begin : one\n"
                                      "         assign y = a;\n"
                                      "       end\n"
                                      "    default: assign y = ~a;\n"
                                      "  endcase\n",
                                      /*sv_mode*/ false);
    ASSERT_EQ(pair.bare_rc, 0);
    ASSERT_EQ(pair.region_rc, 0);
    EXPECT_EQ(pair.bare, pair.region);
}

// Each construct outside a region gets a region of its own, beside the
// other module items, in source order.
TEST(VerilogParserGenerate, bare_construct_shape)
{
    const auto design =
        parse_design("module t #(parameter P = 1) (input [1:0] a, output [1:0] y);\n"
                     "  genvar g;\n"
                     "  for (g = 0; g < 2; g = g + 1) begin : gb\n"
                     "    assign y[g] = a[g];\n"
                     "  end\n"
                     "  wire w;\n"
                     "  if (P) begin : on\n"
                     "    assign w = a[0];\n"
                     "  end\n"
                     "endmodule\n");
    ASSERT_EQ(design.rc, 0);
    ASSERT_EQ(design.modules.size(), 1u);
    const auto items = design.modules[0]->get_items();
    ASSERT_TRUE(items);
    std::vector<AST::NodeType> types;
    for(const auto &item : *items) {
        types.push_back(item->get_node_type());
    }
    ASSERT_EQ(types.size(), 4u);
    EXPECT_EQ(types[0], AST::NodeType::Genvar);
    EXPECT_EQ(types[1], AST::NodeType::GenerateStatement);
    EXPECT_EQ(types[3], AST::NodeType::GenerateStatement);
    const auto loop = AST::cast_to<AST::GenerateStatement>(*std::next(items->begin()));
    ASSERT_TRUE(loop->get_items());
    ASSERT_EQ(loop->get_items()->size(), 1u);
    EXPECT_TRUE(loop->get_items()->front()->is_node_type(AST::NodeType::ForStatement));
    EXPECT_EQ(loop->get_line(), 3);
}

// An interface body takes generate constructs too (A.1.6
// interface_or_generate_item).
TEST(VerilogParserGenerate, bare_for_in_interface)
{
    const auto design = parse_design("interface bus #(parameter N = 2);\n"
                                     "  logic [N-1:0] v, w;\n"
                                     "  for (genvar i = 0; i < N; i++) begin : gb\n"
                                     "    assign w[i] = v[i];\n"
                                     "  end\n"
                                     "endinterface\n",
                                     /*sv_mode*/ true);
    ASSERT_EQ(design.rc, 0);
    ASSERT_EQ(design.interfaces.size(), 1u);
}
