// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include "../../helpers/helpers.hpp"
#include <veriparse/AST/nodes.hpp>
#include <veriparse/parser/verilog.hpp>
#include <veriparse/importers/yaml_importer.hpp>
#include <veriparse/passes/transformations/module_flattener.hpp>
#include <veriparse/passes/transformations/name_resolution.hpp>
#include <veriparse/passes/transformations/default_resolution.hpp>
#include <veriparse/generators/verilog_generator.hpp>
#include <veriparse/passes/transformations/package_inliner.hpp>
#include <veriparse/logger/logger.hpp>
#include <gtest/gtest.h>
#include <fstream>
#include <iterator>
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
    Passes::Analysis::Module::ModulesMap modules_map;                                              \
    Passes::Analysis::Module::get_module_dictionary(source, modules_map);                          \
                                                                                                   \
    test_helpers.render_node_to_verilog_file(source, test_string + "_before.v");                   \
    test_helpers.render_node_to_dot_file(source, test_string + "_before.dot");                     \
    /* apply the transformation */                                                                 \
    Passes::Transformations::ModuleFlattener flattener(AST::ParamArg::ListPtr(), modules_map);     \
    Passes::Analysis::UniqueDeclaration::seed(0);                                                  \
    ASSERT_TRUE(modules_map.count(test_name) == 1);                                                \
    flattener.run(modules_map[test_name]);                                                         \
    ASSERT_AST_IS_TREE(modules_map[test_name]); /* pass output must stay a proper tree */          \
    test_helpers.render_node_to_verilog_file(source, test_string + ".v");                          \
    test_helpers.render_node_to_yaml_file(source, test_string + ".yaml");                          \
    test_helpers.render_node_to_dot_file(source, test_string + ".dot");                            \
                                                                                                   \
    /* load the reference */                                                                       \
    std::string test_ref_suffix = "refs/module_flattener_";                                        \
    const std::string ref_filename = test_ref_suffix + test_name;                                  \
    AST::Node::Ptr source_ref =                                                                    \
        Importers::YAMLImporter().import(test_helpers.get_yaml_filename(ref_filename).c_str());    \
    test_helpers.render_node_to_verilog_file(source_ref, test_string + "_ref.v");                  \
    ASSERT_TRUE(source_ref != nullptr);                                                            \
                                                                                                   \
    /* Check parsed against reference */                                                           \
    ASSERT_TRUE(source_ref->is_equal(*source, false))

// SystemVerilog cases (interfaces, packages, typedefs): parse in SV mode,
// inline packages and resolve names — the veriflat front-end order — then
// flatten with the interface dictionary.
#define TEST_CORE_SV                                                                               \
    ENABLE_LOGGER;                                                                                 \
                                                                                                   \
    Parser::Verilog verilog;                                                                       \
    verilog.set_sv_mode(true);                                                                     \
    verilog.parse(test_helpers.get_sv_filename(test_name));                                        \
    AST::Node::Ptr source = verilog.get_source();                                                  \
    ASSERT_TRUE(source != nullptr);                                                                \
                                                                                                   \
    ASSERT_EQ(0, Passes::Transformations::PackageInliner().run(source));                           \
                                                                                                   \
    Passes::Transformations::NameResolution resolution;                                            \
    ASSERT_EQ(0, resolution.run(source));                                                          \
                                                                                                   \
    Passes::Analysis::Module::ModulesMap modules_map;                                              \
    Passes::Analysis::Module::get_module_dictionary(source, modules_map);                          \
    Passes::Analysis::Module::InterfacesMap interfaces_map;                                        \
    Passes::Analysis::Module::get_interface_dictionary(source, interfaces_map);                    \
                                                                                                   \
    test_helpers.render_node_to_verilog_file(source, test_string + "_before.sv");                  \
    Passes::Transformations::ModuleFlattener flattener(AST::ParamArg::ListPtr(), modules_map,      \
                                                       true, interfaces_map);                      \
    Passes::Analysis::UniqueDeclaration::seed(0);                                                  \
    ASSERT_TRUE(modules_map.count(test_name) == 1);                                                \
    ASSERT_EQ(0, flattener.run(modules_map[test_name]));                                           \
    ASSERT_AST_IS_TREE(modules_map[test_name]); /* pass output must stay a proper tree */          \
    test_helpers.render_node_to_verilog_file(source, test_string + ".sv");                         \
    test_helpers.render_node_to_yaml_file(source, test_string + ".yaml");                          \
    test_helpers.render_node_to_dot_file(source, test_string + ".dot");                            \
                                                                                                   \
    /* load the reference */                                                                       \
    std::string test_ref_suffix = "refs/module_flattener_";                                        \
    const std::string ref_filename = test_ref_suffix + test_name;                                  \
    AST::Node::Ptr source_ref =                                                                    \
        Importers::YAMLImporter().import(test_helpers.get_yaml_filename(ref_filename).c_str());    \
    test_helpers.render_node_to_verilog_file(source_ref, test_string + "_ref.sv");                 \
    ASSERT_TRUE(source_ref != nullptr);                                                            \
                                                                                                   \
    /* Check parsed against reference */                                                           \
    ASSERT_TRUE(source_ref->is_equal(*source, false))

// Illegal-input Verilog cases: the flattener must reject the design (non-zero).
#define TEST_ERROR                                                                                 \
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
    Passes::Transformations::ModuleFlattener flattener(AST::ParamArg::ListPtr(), modules_map);     \
    Passes::Analysis::UniqueDeclaration::seed(0);                                                  \
    ASSERT_TRUE(modules_map.count(test_name) == 1);                                                \
    ASSERT_NE(0, flattener.run(modules_map[test_name]))

// Illegal-input cases: the flattener must reject the design (non-zero).
#define TEST_ERROR_SV                                                                              \
    ENABLE_LOGGER;                                                                                 \
                                                                                                   \
    Parser::Verilog verilog;                                                                       \
    verilog.set_sv_mode(true);                                                                     \
    verilog.parse(test_helpers.get_sv_filename(test_name));                                        \
    AST::Node::Ptr source = verilog.get_source();                                                  \
    ASSERT_TRUE(source != nullptr);                                                                \
                                                                                                   \
    ASSERT_EQ(0, Passes::Transformations::PackageInliner().run(source));                           \
                                                                                                   \
    Passes::Transformations::NameResolution resolution;                                            \
    ASSERT_EQ(0, resolution.run(source));                                                          \
                                                                                                   \
    Passes::Analysis::Module::ModulesMap modules_map;                                              \
    Passes::Analysis::Module::get_module_dictionary(source, modules_map);                          \
    Passes::Analysis::Module::InterfacesMap interfaces_map;                                        \
    Passes::Analysis::Module::get_interface_dictionary(source, interfaces_map);                    \
                                                                                                   \
    Passes::Transformations::ModuleFlattener flattener(AST::ParamArg::ListPtr(), modules_map,      \
                                                       true, interfaces_map);                      \
    Passes::Analysis::UniqueDeclaration::seed(0);                                                  \
    ASSERT_TRUE(modules_map.count(test_name) == 1);                                                \
    ASSERT_NE(0, flattener.run(modules_map[test_name]))

// Same as TEST_ERROR_SV, and additionally pins the diagnostic the user reads:
// a rejection's message is a documented contract (the ADR error catalogues),
// so a reword must not drift from it silently. The sinks are dropped first so
// the log file this test wrote is flushed and closed before it is read back.
// Read the run's log back and assert it carries `expected`. Shared by the
// Verilog and SystemVerilog variants below, which differ only in which parse
// and flatten they run first.
#define EXPECT_LOG_CONTAINS(expected)                                                              \
    Logger::remove_all_sinks();                                                                    \
    do {                                                                                           \
        std::ifstream _log(test_string + ".log");                                                  \
        ASSERT_TRUE(_log.good()) << "no log file for " << test_string;                             \
        const std::string _text((std::istreambuf_iterator<char>(_log)),                            \
                                std::istreambuf_iterator<char>());                                 \
        EXPECT_NE(std::string::npos, _text.find(expected))                                         \
            << "diagnostic does not contain \"" << (expected) << "\"";                             \
    } while(0)

#define TEST_ERROR_SV_MSG(expected)                                                                \
    TEST_ERROR_SV;                                                                                 \
    EXPECT_LOG_CONTAINS(expected)

// The plain Verilog counterpart of TEST_ERROR_SV_MSG.
#define TEST_ERROR_MSG(expected)                                                                   \
    TEST_ERROR;                                                                                    \
    EXPECT_LOG_CONTAINS(expected)

TEST(PassesTransformation_ModuleFlattener, instance0) { TEST_CORE; }
TEST(PassesTransformation_ModuleFlattener, instance1) { TEST_CORE; }
TEST(PassesTransformation_ModuleFlattener, instance2) { TEST_CORE; }
TEST(PassesTransformation_ModuleFlattener, instance3) { TEST_CORE; }
TEST(PassesTransformation_ModuleFlattener, instance4) { TEST_CORE; }
TEST(PassesTransformation_ModuleFlattener, instance5) { TEST_CORE; }
TEST(PassesTransformation_ModuleFlattener, instance6) { TEST_CORE; }
TEST(PassesTransformation_ModuleFlattener, instance7) { TEST_CORE; }
TEST(PassesTransformation_ModuleFlattener, instance8) { TEST_CORE; }
TEST(PassesTransformation_ModuleFlattener, defparam4) { TEST_CORE; }
TEST(PassesTransformation_ModuleFlattener, deadcode6) { TEST_CORE; }
TEST(PassesTransformation_ModuleFlattener, scoped0) { TEST_CORE; }
// Same-named blocks in the two arms of a conditional generate (§27.5):
// legal, and walked by LoopUnrolling before branch selection.
TEST(PassesTransformation_ModuleFlattener, genif_same_name0) { TEST_CORE; }
// Same-named arms of ONE conditional construct are legal whatever they
// contain (§27.5): here inner named loops driven by different genvars, so the
// two arms derive different rename suffixes for the same scope path.
TEST(PassesTransformation_ModuleFlattener, genif_arms_genvar0) { TEST_CORE; }
// Two DIFFERENT conditional constructs may not share a block name (§27.5) —
// both are instantiated here, so the collision is a hard error.
TEST(PassesTransformation_ModuleFlattener, genif_dup_scope0) { TEST_ERROR; }
// A hierarchical reference into a dissolved loop scope with an out-of-range
// index must be diagnosed, not emitted verbatim.
TEST(PassesTransformation_ModuleFlattener, loop_dangling_ref0) { TEST_ERROR; }
// A 4-state enum with x/z item values is legal (§6.19) and must flatten.
TEST(PassesTransformation_ModuleFlattener, enum_x_value0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, instance_array_scoped0) { TEST_CORE; }
// Instance array whose elements take several bits each: split_array slices the
// actual with a part-select instead of indexing it (the width_div > 1 path).
TEST(PassesTransformation_ModuleFlattener, instance_array_slice0) { TEST_CORE; }

// §7.1.6 decides by bit length: equal to the port connects to each instance,
// different part-selects per instance, and anything that fits neither "shall be
// considered an error". These pin the three outcomes.
TEST(PassesTransformation_ModuleFlattener, instance_array_replicate0) { TEST_CORE; }
TEST(PassesTransformation_ModuleFlattener, instance_array_badwidth0)
{
    TEST_ERROR_MSG("24 bit(s) for 2 instance(s) of an 8 bit(s) port");
}
TEST(PassesTransformation_ModuleFlattener, instance_array_unmeasured0)
{
    TEST_ERROR_MSG("for 2 instance(s) of an 8 bit(s) port");
}
// The measurable counterpart still slices, and an unmeasurable actual on a
// non-arrayed instance stays legal — there the width decides nothing.
TEST(PassesTransformation_ModuleFlattener, instance_array_measured0) { TEST_CORE; }

// An unpacked actual is distributed one element per instance, so its outer
// dimension must match the instance range. Both mismatches say so with the
// two counts, rather than describing where the split gave up.
TEST(PassesTransformation_ModuleFlattener, instance_array_unpacked_more0)
{
    TEST_ERROR_MSG("holds 4 element(s) for 2 instance(s)");
}
TEST(PassesTransformation_ModuleFlattener, instance_array_unpacked_fewer0)
{
    TEST_ERROR_MSG("holds 2 element(s) for 4 instance(s)");
}
// A runtime (non-constant) index into a split instance array cannot select a
// unique flattened element: the flattener rejects it instead of leaving a
// dangling hierarchical reference.
TEST(PassesTransformation_ModuleFlattener, hier_err_runtime_index0) { TEST_ERROR; }
// A child-output actual that is a hierarchical reference to a non-interface
// net is not a drivable local net: the flattener rejects it loudly.
TEST(PassesTransformation_ModuleFlattener, hier_err_out0) { TEST_ERROR; }
TEST(PassesTransformation_ModuleFlattener, shmemif) { TEST_CORE; }
TEST(PassesTransformation_ModuleFlattener, alu_dsp) { TEST_CORE; }

// Interface elaboration (ADR-0008 §2): interface instances flatten as
// pseudo-modules; direct member accesses resolve to the flattened signals.
TEST(PassesTransformation_ModuleFlattener, iface_inst0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_header0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_param0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_body0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_err_module_in_iface0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_err_top_port0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_err_bad_modport0) { TEST_ERROR_SV; }

// Driving a member the modport declares input (§25.5): the directions are
// declared as if inside the module, so an input may be read and never driven.
TEST(PassesTransformation_ModuleFlattener, iface_err_modport_input_assign0)
{
    TEST_ERROR_SV_MSG("is an input of modport");
}
TEST(PassesTransformation_ModuleFlattener, iface_err_modport_input_proc0)
{
    TEST_ERROR_SV_MSG("is an input of modport");
}
// A select does not launder the direction: the target is still the member.
TEST(PassesTransformation_ModuleFlattener, iface_err_modport_input_select0)
{
    TEST_ERROR_SV_MSG("is an input of modport");
}
// Listing a member twice leaves its direction undefined — rejected, not
// resolved by source order.
TEST(PassesTransformation_ModuleFlattener, iface_err_modport_dup0)
{
    TEST_ERROR_SV_MSG("more than once");
}
// An arrayed port carries its index on the hier label, outside any Indirect.
// The index is a read, so the §25.5 check must stay silent and the real
// limitation — the non-constant index — must be what is reported.
TEST(PassesTransformation_ModuleFlattener, iface_modport_array_idx0)
{
    TEST_ERROR_SV_MSG("non-constant index");
}

// A SystemVerilog logic variable accepts a child-output connection
// (continuous assignment to a variable, IEEE 1800-2017 §10.3.2).
TEST(PassesTransformation_ModuleFlattener, logic_out0) { TEST_CORE_SV; }

// Typedef inlining (ADR-0009): typedefs substitute to concrete types before
// flattening, so the flat output carries no typedef and no NamedType.
TEST(PassesTransformation_ModuleFlattener, tdef_collision0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, tdef_port0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, tdef_pkg0) { TEST_CORE_SV; }
// The Dimensions-blindness repro: a typedef-typed actual on an instance
// array must split element-wise, not truncate to a shared scalar.
TEST(PassesTransformation_ModuleFlattener, tdef_array0) { TEST_CORE_SV; }
// Enum decl types lower to their base (ADR-0009 §4): a child instantiated
// twice must not re-declare its enumerators in the flat output.
TEST(PassesTransformation_ModuleFlattener, tdef_enum0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, enum_dup0) { TEST_CORE_SV; }
// Array typedef (ADR-0009 §5): the alias dims append after the declaration's
// own dims — `word_t bank [2]` with `typedef logic [7:0] word_t [4]` is
// `logic [7:0] bank [2][4]`.
TEST(PassesTransformation_ModuleFlattener, tdef_dims0) { TEST_CORE_SV; }
// A forward typedef completed in the same scope; the enum-typedef cast
// lowers to a SizeCast of the alias width (§6.24.1).
TEST(PassesTransformation_ModuleFlattener, tdef_forward0) { TEST_CORE_SV; }
// `$bits` of a typedef name folds to the alias width (ADR-0020); a value
// declaration of the same name shadows the typedef.
TEST(PassesTransformation_ModuleFlattener, tdef_bits0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, tdef_err_bits_query0)
{
    TEST_ERROR_SV_MSG("only $bits of a type is evaluated");
}
// Packed dims after a type name make a packed array of the alias (ADR-0020).
TEST(PassesTransformation_ModuleFlattener, tdef_packed0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, tdef_packed1) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, tdef_err_packed_atom0)
{
    TEST_ERROR_SV_MSG("can be packed (IEEE 1800-2017 7.4.1)");
}
TEST(PassesTransformation_ModuleFlattener, tdef_err_packed_signed0)
{
    TEST_ERROR_SV_MSG("packed array of signed typedef 's4_t' is not supported");
}
// A size cast sized by a constant function call folds to a literal width.
TEST(PassesTransformation_ModuleFlattener, size_cast_call0) { TEST_CORE_SV; }
// A null statement and an empty block wherever a statement is required
// (ADR-0022 §2).
TEST(PassesTransformation_ModuleFlattener, null_stmt0) { TEST_CORE_SV; }
// Attribute-decorated declarations bind and lower like plain ones (ADR-0022 §3).
TEST(PassesTransformation_ModuleFlattener, attr_decl0) { TEST_CORE_SV; }
// A localparam of the parameter port list is inlined (ADR-0022 §4).
TEST(PassesTransformation_ModuleFlattener, header_localparam0) { TEST_CORE_SV; }
// Instance names the enclosing module already uses move aside, exactly, and
// hierarchical references follow (ADR-0022 §5).
TEST(PassesTransformation_ModuleFlattener, rename_collision0) { TEST_CORE_SV; }
// Immediate assertions are carried through flattening (ADR-0023).
TEST(PassesTransformation_ModuleFlattener, assert0) { TEST_CORE_SV; }
// A loop that is not unrolled keeps its header declaration (ADR-0024).
TEST(PassesTransformation_ModuleFlattener, for_kept0) { TEST_CORE_SV; }
// A path from the parent into a generate block whose local was renamed
// (ADR-0030 §2).
TEST(PassesTransformation_ModuleFlattener, hier_renamed_local0) { TEST_CORE_SV; }
// A path from the parent into a task, or into a block of a process, of an
// instance is refused.
TEST(PassesTransformation_ModuleFlattener, hier_subroutine0)
{
    TEST_ERROR_SV_MSG("goes into a block of a process or into a subroutine of instance 'u'");
}
TEST(PassesTransformation_ModuleFlattener, hier_process_block0)
{
    TEST_ERROR_SV_MSG("goes into a block of a process or into a subroutine of instance 'u'");
}
// And so is one into what a generate block without a name declares.
TEST(PassesTransformation_ModuleFlattener, hier_unnamed_generate0)
{
    TEST_ERROR_SV_MSG("'blk' is declared in a generate block without a name of instance 'u'");
}
// Hierarchical names into a named block and into a generate block, in the
// module and through an instance (ADR-0025).
TEST(PassesTransformation_ModuleFlattener, hier_block0) { TEST_CORE_SV; }
// A header port, a header parameter and a for-header variable named like a
// wildcard-imported typedef: `$bits` measures the value (ADR-0020).
TEST(PassesTransformation_ModuleFlattener, bits_shadow_header0) { TEST_CORE_SV; }
// Typedef error catalogue (ADR-0009 §10).
TEST(PassesTransformation_ModuleFlattener, tdef_err_unknown0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, tdef_err_order0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, tdef_err_dup0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, tdef_err_forward0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, tdef_err_dims_cast0) { TEST_ERROR_SV; }
// An array typedef in a subroutine return type has no inlined rendering.
TEST(PassesTransformation_ModuleFlattener, tdef_err_array_ret0) { TEST_ERROR_SV; }

// Regression pins for the ADR-0009 review findings — legal SystemVerilog
// that the typedef/package inlining once wrongly rejected.
//
// A cast to a default-based enum typedef: the base is `int` (§6.19.3), so the
// alias is a signed 32-bit atom — it lowers to signed'(32'(x)).
TEST(PassesTransformation_ModuleFlattener, tdef_enum_int_cast0) { TEST_CORE_SV; }
// A compilation-unit typedef aliasing a package-scoped type: the unit scope
// resolves before modules copy from it, so the clone is scope-free.
TEST(PassesTransformation_ModuleFlattener, tdef_unit_pkg_alias0) { TEST_CORE_SV; }
// A unit typedef whose package alias depends on a package parameter: the
// dependency chain rides into the module, and the final strip leaves no
// dependency copy at top level (the grammar admits only design elements).
TEST(PassesTransformation_ModuleFlattener, tdef_unit_pkg_param0) { TEST_CORE_SV; }
// A compilation-unit typedef used inside an interface body: interfaces are
// importing scopes like modules and receive the $unit typedefs.
TEST(PassesTransformation_ModuleFlattener, tdef_unit_iface0) { TEST_CORE_SV; }
// Subroutine-local typedefs (A.2.7): body-scoped substitution, and a
// task-local alias shadowing the module-level one at another width.
TEST(PassesTransformation_ModuleFlattener, tdef_tf0) { TEST_CORE_SV; }
// A constant call to a function with a local typedef folds at the second
// ConstantFolding, once the body is typedef-free.
TEST(PassesTransformation_ModuleFlattener, tdef_tf_const0) { TEST_CORE_SV; }
// A subroutine-local typedef does not escape its body (§6.18).
TEST(PassesTransformation_ModuleFlattener, tdef_err_tf_leak0) { TEST_ERROR_SV; }
// Type parameters (ADR-0010): keyword override, parent-typedef identifier
// override, and default binding — all reduce to typedefs and flatten.
TEST(PassesTransformation_ModuleFlattener, tdef_type_param0) { TEST_CORE_SV; }
// Type-parameter error catalogue (ADR-0010 §8).
TEST(PassesTransformation_ModuleFlattener, tdef_tp_err_nodefault0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, tdef_tp_err_notatype0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, tdef_tp_err_valuetype0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, tdef_tp_err_local0) { TEST_ERROR_SV; }
// A subroutine-local parameter is not an overridable module formal.
TEST(PassesTransformation_ModuleFlattener, tdef_tp_err_funcparam0) { TEST_ERROR_SV; }
// A type actual with a runtime-dependent width is rejected (§6.20.2).
TEST(PassesTransformation_ModuleFlattener, tdef_tp_err_nonconst0) { TEST_ERROR_SV; }
// A body `parameter type` after the typedef it names reduces in place (§6.18).
TEST(PassesTransformation_ModuleFlattener, tdef_tp_order0) { TEST_CORE_SV; }
// An array-typedef type actual carries its unpacked dims into the child.
TEST(PassesTransformation_ModuleFlattener, tdef_tp_array0) { TEST_CORE_SV; }
// A bodiless module with a header type parameter gains a body for the splice.
TEST(PassesTransformation_ModuleFlattener, tdef_tp_sink0) { TEST_CORE_SV; }
// A scoped type actual reduces to the bare-identifier case (ADR-0010 §4).
TEST(PassesTransformation_ModuleFlattener, tdef_tp_pkg0) { TEST_CORE_SV; }
// Chained parameterization: a parent forwards its own type param (`.T(T)`).
TEST(PassesTransformation_ModuleFlattener, tdef_tp_chain0) { TEST_CORE_SV; }

// Packed struct/union lowering (ADR-0011): declaration types become their
// equivalent vectors, member accesses become constant part-selects.
TEST(PassesTransformation_ModuleFlattener, struct_basic0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, struct_port0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, struct_array0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, struct_signed0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, struct_union0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, struct_func0) { TEST_CORE_SV; }
// Member selects normalize against the member's declared range (§7.4.2).
TEST(PassesTransformation_ModuleFlattener, struct_range0) { TEST_CORE_SV; }
// A signed member in an lvalue's index keeps its signed'() (rvalue context).
TEST(PassesTransformation_ModuleFlattener, struct_signed_idx0) { TEST_CORE_SV; }
// Indexed part-selects fold; never a select stacked on a part-select.
TEST(PassesTransformation_ModuleFlattener, struct_idxsel0) { TEST_CORE_SV; }
// A struct-typed function return lowers; `fname.member` writes resolve.
TEST(PassesTransformation_ModuleFlattener, struct_func_ret0) { TEST_CORE_SV; }
// Aggregate error catalogue (ADR-0011 §6).
// The rejections below pin their diagnostic: each says what is unsupported and
// why, and none claims the user's RTL is illegal when it is merely unhandled.
// An assignment pattern against a packed aggregate must lower with the
// declaration it targets (§10.9), not survive into the output.
TEST(PassesTransformation_ModuleFlattener, struct_pattern0) { TEST_CORE_SV; }
// Nested aggregates: recursive `default:` (§10.9.2), a nested pattern value,
// and a pattern targeting a member rather than the whole declaration.
TEST(PassesTransformation_ModuleFlattener, struct_pattern1) { TEST_CORE_SV; }
// A pattern also appears as a declaration initializer and a net's continuous
// assignment, and must lower there too.
TEST(PassesTransformation_ModuleFlattener, struct_pattern_init0) { TEST_CORE_SV; }
// Forms with no correct lowering are rejected, never concatenated blindly.
TEST(PassesTransformation_ModuleFlattener, struct_err_pattern_union0)
{
    TEST_ERROR_SV_MSG("packed union");
}
TEST(PassesTransformation_ModuleFlattener, struct_err_pattern_array0)
{
    TEST_ERROR_SV_MSG("array");
}
TEST(PassesTransformation_ModuleFlattener, struct_err_pattern_mixed0)
{
    TEST_ERROR_SV_MSG("positional and keyed");
}
TEST(PassesTransformation_ModuleFlattener, struct_err_pattern_hierkey0)
{
    TEST_ERROR_SV_MSG("top level");
}
TEST(PassesTransformation_ModuleFlattener, struct_err_unpacked0)
{
    TEST_ERROR_SV_MSG("unpacked struct is not supported yet");
}
// §7.3: an unpacked union shares one storage location, so the field-splitting
// lowering promised for structs cannot apply to it.
TEST(PassesTransformation_ModuleFlattener, struct_err_unpacked_union0)
{
    TEST_ERROR_SV_MSG("unpacked union is not supported yet");
}
TEST(PassesTransformation_ModuleFlattener, struct_err_member0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, struct_err_union_width0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, struct_err_packed_array0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, struct_err_mdim_sel0) { TEST_ERROR_SV; }

// Interface ports on children (ADR-0008 §3/§4): references through the port
// alias the connected instance's flattened signals.
TEST(PassesTransformation_ModuleFlattener, iface_port0) { TEST_CORE_SV; }
// Two ports where the second is named like the first port's actual: the
// single-pass rewrite must not re-capture the first rewrite's result.
TEST(PassesTransformation_ModuleFlattener, iface_alias_capture0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_modport0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_modport1) { TEST_CORE_SV; }

// Modport directions (§25.5): reading an output is legal, as is an input used
// as the index of a written lvalue — an index is a read, whatever it indexes.
TEST(PassesTransformation_ModuleFlattener, iface_modport_dirs0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_chain0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_out0) { TEST_CORE_SV; }
// Subroutine calls through the children's interface ports (ADR-0015 §5.2):
// each child clone splices before its port dissolves, two instances of the
// same child yield two prefixed task copies with retargeted members.
TEST(PassesTransformation_ModuleFlattener, iface_call0) { TEST_CORE_SV; }
// The ADR-0015 §5.2 sharpness, both directions pinned: a call through a
// modport-qualified port works when the spliced body respects the modport…
TEST(PassesTransformation_ModuleFlattener, iface_call_modport0) { TEST_CORE_SV; }
// …and a body writing an input-declared member, or touching an unlisted
// one, is refused by the caller-side §25.5/§25.10 checks — stricter than
// IEEE's interface-internal method access, conservative and loud.
TEST(PassesTransformation_ModuleFlattener, iface_call_err_modport_dir0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_call_err_modport_vis0) { TEST_ERROR_SV; }
// A spliced body reading the interface's own header port: `p.clk` rides the
// same member path as a body net and retargets through the connection.
TEST(PassesTransformation_ModuleFlattener, iface_call_hdrport0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_err_hdr_modport0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_err_conn_modport0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_err_modport_mismatch0) { TEST_ERROR_SV; }
// A chained interface port declared with a bogus modport must be reported,
// not crash the modport lookup.
TEST(PassesTransformation_ModuleFlattener, iface_err_chained_modport0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_err_not_in_modport0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_err_no_member0) { TEST_ERROR_SV; }
// An interface enumerator is a constant, not an aliasable signal: a reference
// through a port (p.EN_IDLE) is rejected.
TEST(PassesTransformation_ModuleFlattener, iface_err_enum_member0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_err_unconnected0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_err_type_mismatch0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_err_nested_path0) { TEST_ERROR_SV; }

// Interface arrays (ADR-0008 §5): element-wise, index-preserving connection.
TEST(PassesTransformation_ModuleFlattener, iface_array0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_array1) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_array_port0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_array_shared0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_elem0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_err_array_range0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_err_array_nonconst0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_err_array_noindex0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_err_array_bogus0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_err_member_actual0) { TEST_ERROR_SV; }
// Opposite-direction formal/actual array ranges (u[0:1] vs v[1:0]) require
// left-to-left remapping, deferred past v1: rejected as a range mismatch.
TEST(PassesTransformation_ModuleFlattener, iface_array_pairing0) { TEST_ERROR_SV; }

// Nested interfaces (ADR-0008 §8.1): recursive elaboration, structural
// port-path validation, nested actuals.
TEST(PassesTransformation_ModuleFlattener, iface_nested0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_nested_port0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_nested_actual0) { TEST_CORE_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_err_nested_cycle0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_err_nested_member0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ModuleFlattener, iface_err_nested_modport0) { TEST_ERROR_SV; }

// Known gaps: legal designs that flatten wrongly or not at all today. Each
// test states the expected result and is disabled until the construct is
// supported; ctest lists it as not run, so the gap stays visible.
namespace
{

struct Flattened
{
    int rc = 1;
    std::string text; // the flattened top `t`, when flattening succeeds
};

// The veriflat front end on `text`: name and default resolution, then the
// flattener on module `t`.
Flattened flatten_design(const std::string &text, bool sv_mode = false)
{
    Flattened result;
    Parser::Verilog verilog;
    verilog.set_sv_mode(sv_mode);
    std::istringstream stream(text);
    if(verilog.parse(stream) != 0 || !verilog.get_source()) {
        return result;
    }
    const std::vector<AST::Node::Ptr> sources{verilog.get_source()};
    if(Passes::Transformations::NameResolution().run_design(sources) != 0 ||
       Passes::Transformations::DefaultResolution(sv_mode).run_design(sources) != 0) {
        return result;
    }
    Passes::Analysis::Module::ModulesMap modules_map;
    Passes::Analysis::Module::get_module_dictionary(verilog.get_source(), modules_map);
    if(modules_map.count("t") != 1) {
        return result;
    }
    Passes::Transformations::ModuleFlattener flattener(AST::ParamArg::ListPtr(), modules_map);
    Passes::Analysis::UniqueDeclaration::seed(0);
    result.rc = flattener.run(modules_map["t"]);
    if(result.rc == 0) {
        result.text = Generators::VerilogGenerator().render(modules_map["t"]);
    }
    return result;
}

} // namespace

// A function declared in a generate block is local to it (IEEE 1800-2017
// §27.5) and may share a name with one of the module. Today the block's is
// moved into the module unrenamed: "function f already declared".
TEST(KnownGap_ModuleFlattener, DISABLED_generate_block_function)
{
    const auto r = flatten_design("module t(input a, output y0, output y1);\n"
                                  "  function f(input i); f = i; endfunction\n"
                                  "  generate if (1) begin : g\n"
                                  "    function f(input i); f = ~i; endfunction\n"
                                  "    assign y0 = f(a);\n"
                                  "  end endgenerate\n"
                                  "  assign y1 = f(a);\n"
                                  "endmodule\n");
    ASSERT_EQ(r.rc, 0);
}

// A hierarchical name into a generate block (§27.5, §23.6), from inside the
// block or from the module, follows the declaration out of the dissolved
// block (ADR-0025).
TEST(PassesTransformation_ModuleFlattener, generate_block_hierarchical_name)
{
    const auto r = flatten_design("module t(input a, output y0, output y1);\n"
                                  "  generate if (1) begin : blk\n"
                                  "    wire m;\n"
                                  "    assign blk.m = a;\n"
                                  "    assign y0 = blk.m;\n"
                                  "  end endgenerate\n"
                                  "  assign y1 = blk.m;\n"
                                  "endmodule\n");
    ASSERT_EQ(r.rc, 0);
    EXPECT_NE(r.text.find("assign blk__m = a;"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("assign y0 = blk__m;"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("assign y1 = blk__m;"), std::string::npos) << r.text;
}

// An output port connects to a variable, a net or a concatenation of them
// (IEEE 1800-2017 §23.3.3.2): an unbased unsized literal is a constant like
// any other, never the target of the generated assignment.
TEST(PassesTransformation_ModuleFlattener, flat_err_output_unbased0)
{
    TEST_ERROR_SV_MSG("Invalid expression in an output port");
}

// An instance name holding `$` is prefixed as written (IEEE 1800-2017 5.6).
TEST(PassesTransformation_ModuleFlattener, hier_dollar_instance_name)
{
    const auto r = flatten_design("module ch(input logic a, output logic y);\n"
                                  "  logic s;\n"
                                  "  assign s = ~a;\n"
                                  "  assign y = s;\n"
                                  "endmodule\n"
                                  "module t(input logic a, output logic y, output logic z);\n"
                                  "  ch u$1 (.a(a), .y(y));\n"
                                  "  assign z = u$1.s;\n"
                                  "endmodule\n",
                                  true);
    ASSERT_EQ(r.rc, 0);
    EXPECT_NE(r.text.find("assign u$1_s = ~u$1_a;"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("assign z = u$1_s;"), std::string::npos) << r.text;
}

// `u.v_t` and `u.v.t` flatten to the same name `u_v_t`: each reference
// follows its own declaration, whichever was moved aside (ADR-0025).
TEST(PassesTransformation_ModuleFlattener, hier_same_flat_name)
{
    const auto r = flatten_design("module gc(input logic a, output logic y);\n"
                                  "  logic t;\n"
                                  "  assign t = ~a;\n"
                                  "  assign y = t;\n"
                                  "endmodule\n"
                                  "module ch(input logic a, output logic y);\n"
                                  "  logic v_t;\n"
                                  "  logic w;\n"
                                  "  assign v_t = a;\n"
                                  "  gc v (.a(v_t), .y(w));\n"
                                  "  assign y = w ^ v_t;\n"
                                  "endmodule\n"
                                  "module t(input logic a, output logic y, output logic p,\n"
                                  "         output logic q);\n"
                                  "  ch u (.a(a), .y(y));\n"
                                  "  assign p = u.v_t;\n"
                                  "  assign q = u.v.t;\n"
                                  "endmodule\n",
                                  true);
    ASSERT_EQ(r.rc, 0);
    EXPECT_NE(r.text.find("assign u_v_t = u_a;"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("assign p = u_v_t;"), std::string::npos) << r.text;
    EXPECT_EQ(r.text.find("assign q = u_v_t;"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("assign q = u_v_t_"), std::string::npos) << r.text;
}

// A path that leaves the flattened instance through a kept instance: the
// names past it belong to another module and stay as written. The module's
// own references follow the same rule, and may start at the module's name
// (IEEE 1800-2017 23.6, 23.8).
TEST(PassesTransformation_ModuleFlattener, hier_kept_instance_and_own_paths)
{
    const auto r = flatten_design("module ch(input logic a, output logic y, output logic k);\n"
                                  "  logic w;\n"
                                  "  bb u_bb (.a(a), .y(w));\n"
                                  "  always_comb begin : blk\n"
                                  "    logic tmp;\n"
                                  "    tmp = ~a;\n"
                                  "    y = tmp ^ w;\n"
                                  "  end\n"
                                  "  assign k = blk.tmp ^ u_bb.inner ^ ch.w;\n"
                                  "  if (1) begin : g\n"
                                  "    bb kept (.a(a), .y());\n"
                                  "  end\n"
                                  "endmodule\n"
                                  "module t(input logic a, output logic y, output logic z,\n"
                                  "         output logic k, output logic m);\n"
                                  "  ch u (.a(a), .y(y), .k(k));\n"
                                  "  assign z = u.u_bb.inner ^ t.u.w;\n"
                                  "  assign m = u.g.kept.z;\n"
                                  "endmodule\n",
                                  true);
    ASSERT_EQ(r.rc, 0);
    EXPECT_NE(r.text.find("assign u_k = (u_blk.u_tmp ^ u_u_bb.inner) ^ u_w;"), std::string::npos)
        << r.text;
    EXPECT_NE(r.text.find("assign z = u_u_bb.inner ^ u_w;"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("assign m = u_kept.z;"), std::string::npos) << r.text;
}

// A path that names nothing the instance declares is refused where it is
// resolved, and so is a path through a block of a generate loop.
TEST(PassesTransformation_ModuleFlattener, hier_err_unresolved)
{
    const std::string child = "module ch(input logic [1:0] a, output logic [1:0] y);\n"
                              "  for (genvar gi = 0; gi < 2; gi++) begin : gl\n"
                              "    logic v;\n"
                              "    assign v = ~a[gi];\n"
                              "    assign y[gi] = v;\n"
                              "  end\n"
                              "endmodule\n";
    const std::string top = "module t(input logic [1:0] a, output logic [1:0] y,\n"
                            "         output logic z);\n"
                            "  ch u (.a(a), .y(y));\n";
    EXPECT_NE(flatten_design(child + top + "  assign z = u.gone;\nendmodule\n", true).rc, 0);
    EXPECT_NE(flatten_design(child + top + "  assign z = u.gl[1].v;\nendmodule\n", true).rc, 0);
}

// A call to a function whose return type is a typedef has the width of that
// type, wherever it is folded: in a concatenation, in an untyped parameter
// (IEEE 1800-2017 §6.20.2, §11.4.12) and in a size query.
TEST(PassesTransformation_ModuleFlattener, typedef_return_width)
{
    const auto r = flatten_design("module t(output logic [15:0] o, output logic [15:0] p,\n"
                                  "         output logic [15:0] q);\n"
                                  "  typedef logic [7:0] byte_t;\n"
                                  "  function automatic byte_t tf(input logic [7:0] v);\n"
                                  "    return v;\n"
                                  "  endfunction\n"
                                  "  localparam P = ~{tf(3), 1'b0};\n"
                                  "  localparam W = $bits({tf(3), 1'b0});\n"
                                  "  logic [W-1:0] z;\n"
                                  "  assign z = '1;\n"
                                  "  assign o = P;\n"
                                  "  assign p = {tf(3), 1'b0};\n"
                                  "  assign q = z;\n"
                                  "endmodule\n",
                                  true);
    ASSERT_EQ(r.rc, 0);
    EXPECT_NE(r.text.find("assign o = ~{ 8'd3, 1'b0 };"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("assign p = { 8'd3, 1'b0 };"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("$bits({8'd3,1'b0})"), std::string::npos) << r.text;
}

// A value takes the type of what receives it (IEEE 1800-2017 §6.12.2,
// §10.8): a real formal or local converts an integral value evaluated at its
// own width, an integral formal gives the argument its width, a shortreal
// local, formal or result holds single precision, and an int parameter
// rounds a real call.
TEST(PassesTransformation_ModuleFlattener, value_takes_declared_type)
{
    const auto r = flatten_design(
        "module t(output logic [31:0] o, output logic [31:0] p, output logic [31:0] q,\n"
        "         output logic [31:0] r, output logic [31:0] s, output logic [31:0] u,\n"
        "         output logic [31:0] w);\n"
        "  function automatic real fr(input real a); return a * 2; endfunction\n"
        "  function automatic int fw(input int a); return a; endfunction\n"
        "  function automatic int fl(input int n); real v; v = -(8'd200); return v; endfunction\n"
        "  function automatic int fs(input int n); shortreal v; v = 16777217; return v;\n"
        "  endfunction\n"
        "  function automatic int fh(input shortreal a); return a; endfunction\n"
        "  function automatic shortreal fg(input int a); return a; endfunction\n"
        "  localparam int A = fr(-(8'd200));\n"
        "  localparam int B = fw(2'b11 * 3'sb101);\n"
        "  localparam int C = fl(0);\n"
        "  localparam int D = fs(0);\n"
        "  localparam int E = fr(2.6);\n"
        "  localparam int F = fh(16777217);\n"
        "  localparam int G = fg(16777217);\n"
        "  assign o = A;\n"
        "  assign p = B;\n"
        "  assign q = C;\n"
        "  assign r = D;\n"
        "  assign s = E;\n"
        "  assign u = F;\n"
        "  assign w = G;\n"
        "endmodule\n",
        true);
    ASSERT_EQ(r.rc, 0);
    EXPECT_NE(r.text.find("assign o = 112;"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("assign p = 15;"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("assign q = 56;"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("assign r = 16777216;"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("assign s = 5;"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("assign u = 16777216;"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("assign w = 16777216;"), std::string::npos) << r.text;
}

// A size cast does not convert a real (IEEE 1800-2017 §6.24.1): a pass that
// writes one in place of a cast to a typedef or of a member of a pattern
// rounds a real constant (§6.12.2), and refuses a real computed at run time.
TEST(PassesTransformation_ModuleFlattener, size_cast_of_a_real)
{
    const auto r = flatten_design(
        "module t(output logic [7:0] o, output logic [15:0] p, output logic [15:0] q);\n"
        "  typedef logic [7:0] b_t;\n"
        "  typedef struct packed { logic [7:0] a; logic [7:0] b; } s_t;\n"
        "  function automatic real fr(input real a); return a * 2; endfunction\n"
        "  s_t st;\n"
        "  s_t sd;\n"
        "  assign st = '{a: 2.5, b: 8'd1};\n"
        "  assign sd = '{default: fr(1.25)};\n"
        "  assign o = b_t'(1.5 * 3);\n"
        "  assign p = st;\n"
        "  assign q = sd;\n"
        "endmodule\n",
        true);
    ASSERT_EQ(r.rc, 0);
    EXPECT_NE(r.text.find("assign st = { 8'sd3, 8'd1 };"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("assign sd = { 8'sd3, 8'sd3 };"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("assign o = 8'd5;"), std::string::npos) << r.text;

    const std::string head = "module t(input logic [7:0] i, output logic [15:0] o);\n"
                             "  typedef logic [7:0] b_t;\n"
                             "  typedef struct packed { logic [7:0] a; logic [7:0] b; } s_t;\n"
                             "  real v;\n"
                             "  s_t st;\n"
                             "  assign v = i * 1.5;\n";
    EXPECT_NE(flatten_design(head + "  assign o = b_t'(v * 2);\nendmodule\n", true).rc, 0);
    EXPECT_NE(flatten_design(head + "  assign o = b_t'($itor(i));\nendmodule\n", true).rc, 0);
    EXPECT_NE(flatten_design(head + "  assign st = '{a: v, b: 8'd1};\n  assign o = st;\n"
                                    "endmodule\n",
                             true)
                  .rc,
              0);
    EXPECT_EQ(flatten_design(head + "  assign o = b_t'(i);\nendmodule\n", true).rc, 0);
    // A variable of a real type named by a typedef is a real too.
    const std::string named = "  typedef real r_t;\n  r_t w;\n  assign w = i * 2.5;\n";
    EXPECT_NE(flatten_design(head + named + "  assign o = b_t'(w);\nendmodule\n", true).rc, 0);
    EXPECT_NE(flatten_design(head + named +
                                 "  assign st = '{a: w, b: 8'd1};\n  assign o = st;\n"
                                 "endmodule\n",
                             true)
                  .rc,
              0);
}

// A real parameter whose value reads a parameter kept declared is inlined
// under a cast to real: the value is converted (IEEE 1800-2017 §6.20.2),
// and what reads it computes on reals.
TEST(PassesTransformation_ModuleFlattener, real_reads_kept_parameter)
{
    const auto r = flatten_design("module t #(parameter int Q) (output logic y);\n"
                                  "  localparam real P = Q;\n"
                                  "  assign y = P / 2 > 3;\n"
                                  "endmodule\n",
                                  true);
    ASSERT_EQ(r.rc, 0);
    EXPECT_NE(r.text.find("assign y = real'(Q) / 2 > 3;"), std::string::npos) << r.text;
}

// An unbased unsized literal compared with a real is self-determined, one
// bit, then converted (IEEE 1800-2017 §5.7.1, §11.8.2).
TEST(PassesTransformation_ModuleFlattener, real_compared_with_unbased_unsized)
{
    const auto r = flatten_design("module t(output logic [7:0] y, output logic [7:0] z);\n"
                                  "  localparam real R = 1.0;\n"
                                  "  localparam real S = 2.0;\n"
                                  "  assign y = (R == '1) ? 5 : 6;\n"
                                  "  assign z = (S == '1) ? 5 : 6;\n"
                                  "endmodule\n",
                                  true);
    ASSERT_EQ(r.rc, 0);
    EXPECT_NE(r.text.find("assign y = 5;"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("assign z = 6;"), std::string::npos) << r.text;
}

// A cast to a type gives the value the sign of the type (IEEE 1800-2017
// §6.24.1), which the size cast written in its place does not: an unsigned
// typedef, or a parameter of an unsigned type sized for an unbased unsized
// literal, is zero-extended, whatever the sign of its operand.
TEST(PassesTransformation_ModuleFlattener, cast_takes_sign_of_type)
{
    const auto r = flatten_design(
        "module t #(parameter int K) (input logic signed [7:0] s, output logic [15:0] o,\n"
        "                             output logic [15:0] p, output logic [15:0] q);\n"
        "  typedef logic [7:0] b_t;\n"
        "  localparam logic [7:0] P = K >>> '0;\n"
        "  assign o = b_t'(s);\n"
        "  assign p = 16'(b_t'(-8'sd1));\n"
        "  assign q = P;\n"
        "endmodule\n",
        true);
    ASSERT_EQ(r.rc, 0);
    EXPECT_NE(r.text.find("assign o = unsigned'(8'(s));"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("assign p = 16'd255;"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("assign q = unsigned'(8'(K >>> '0));"), std::string::npos) << r.text;
}

// A real is printed with the fewest digits that read back as the same value,
// as a legal literal (IEEE 1800-2017 §5.7.2), a large whole number with zeros
// after them; one that is not finite is given by its bits (§20.5).
TEST(PassesTransformation_ModuleFlattener, real_printing)
{
    const auto r = flatten_design(
        "module t(input logic [7:0] i, output logic [63:0] o, output logic [63:0] p,\n"
        "         output logic [63:0] q, output logic [63:0] s, output logic [63:0] u);\n"
        "  localparam real P = 2.6;\n"
        "  localparam real Q = 150;\n"
        "  assign o = $realtobits(P * i);\n"
        "  assign p = $realtobits(Q * i);\n"
        "  assign q = $realtobits(1e-20 * i);\n"
        "  assign s = $realtobits(1e400 * i);\n"
        "  assign u = $realtobits(123456789012345680000.0 * i);\n"
        "endmodule\n",
        true);
    ASSERT_EQ(r.rc, 0);
    EXPECT_NE(r.text.find("$realtobits((2.6 * i))"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("$realtobits((150.0 * i))"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("$realtobits((1e-20 * i))"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("$realtobits((123456789012345680000.0 * i))"), std::string::npos)
        << r.text;
    EXPECT_NE(r.text.find("$realtobits(($bitstoreal(64'h7ff0000000000000) * i))"),
              std::string::npos)
        << r.text;
}

// A block of an instance is read at its own path: the label of one that sits
// in a generate block does not name it from the instance.
TEST(PassesTransformation_ModuleFlattener, hier_err_skipped_label)
{
    const std::string child = "module ch(input logic [7:0] a, output logic [7:0] y);\n"
                              "  if (1) begin : g\n"
                              "    if (1) begin : h logic [7:0] w; assign w = a + 1; end\n"
                              "    always_comb begin : p logic [7:0] t; t = h.w; y = t; end\n"
                              "  end\n"
                              "endmodule\n";
    const std::string top = "module t(input logic [7:0] a, output logic [7:0] y,\n"
                            "         output logic [7:0] z);\n"
                            "  ch u (.a(a), .y(y));\n";
    EXPECT_EQ(flatten_design(child + top + "  assign z = u.g.h.w;\nendmodule\n", true).rc, 0);
    EXPECT_NE(flatten_design(child + top + "  assign z = u.h.w;\nendmodule\n", true).rc, 0);
    EXPECT_NE(flatten_design(child + top + "  assign z = u.p.t;\nendmodule\n", true).rc, 0);
}

// A member of a structure of an instance is not read through a path: the
// structure is a vector once its module is resolved. The whole of it is.
TEST(PassesTransformation_ModuleFlattener, hier_err_member_of_a_structure)
{
    const std::string child = "module ch(input logic [7:0] a, output logic [7:0] y);\n"
                              "  struct packed { logic [3:0] hi; logic [3:0] lo; } s;\n"
                              "  assign s = a;\n"
                              "  assign y = s;\n"
                              "endmodule\n";
    const std::string top = "module t(input logic [7:0] a, output logic [7:0] y,\n"
                            "         output logic [3:0] z);\n"
                            "  ch u (.a(a), .y(y));\n";
    EXPECT_NE(flatten_design(child + top + "  assign z = u.s.hi;\nendmodule\n", true).rc, 0);
    const auto r = flatten_design(child + top + "  assign z = u.s[7:4];\nendmodule\n", true);
    ASSERT_EQ(r.rc, 0);
    EXPECT_NE(r.text.find("assign z = u_s[7:4];"), std::string::npos) << r.text;
}

// Inside a function that returns a type parameter, its name followed by
// another one is a member of the return value, even when the function
// declares that name: the type is not known when the names are resolved. With
// a type that has no members it is refused once the type is known.
TEST(PassesTransformation_ModuleFlattener, hier_return_value_of_a_type_parameter)
{
    const std::string child =
        "module ch #(parameter type T = struct packed { logic [3:0] hi; logic [3:0] lo; })\n"
        "          (input logic [7:0] a, output logic [7:0] y);\n"
        "  function automatic T make(input logic [3:0] hi, input logic [3:0] lo);\n"
        "    make.hi = hi; make.lo = lo;\n"
        "  endfunction\n"
        "  assign y = make(a[3:0], a[7:4]);\n"
        "endmodule\n";
    const std::string top = "module t(input logic [7:0] a, output logic [7:0] y);\n";
    const auto r = flatten_design(child + top + "  ch u (.a(a), .y(y));\nendmodule\n", true);
    ASSERT_EQ(r.rc, 0);
    EXPECT_NE(r.text.find("u_make[7:4] = hi;"), std::string::npos) << r.text;
    EXPECT_NE(
        flatten_design(child + top + "  ch #(.T(logic [7:0])) u (.a(a), .y(y));\nendmodule\n", true)
            .rc,
        0);
}

// A path into a dissolved generate block of an instance takes the name the
// block gave the declaration, not one rebuilt from the label: here `g__w`
// was taken by the module, and the block's `w` was moved aside. A label that
// is no block of the instance is refused.
TEST(PassesTransformation_ModuleFlattener, hier_dissolved_block_renamed)
{
    const std::string child = "module c #(parameter P = 1) (input wire i, output wire o);\n"
                              "  wire g__w = 1'b0;\n"
                              "  if (P) begin : g\n"
                              "    wire w = i;\n"
                              "    if (P) begin : inner wire v = ~i; end\n"
                              "    assign o = w ^ inner.v ^ g__w;\n"
                              "  end\n"
                              "endmodule\n";
    const std::string top = "module t(input wire i, output wire o, x, y);\n"
                            "  c u (.i(i), .o(o));\n";
    const auto r = flatten_design(
        child + top + "  assign x = u.g.w;\n  assign y = u.g.inner.v;\nendmodule\n", true);
    ASSERT_EQ(r.rc, 0);
    EXPECT_NE(r.text.find("wire logic u_g__w = 1'b0;"), std::string::npos) << r.text;
    EXPECT_EQ(r.text.find("assign x = u_g__w;"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("assign x = u_g__w_"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("assign y = u_inner__v;"), std::string::npos) << r.text;

    EXPECT_NE(flatten_design(child + top + "  assign x = u.nope.w;\nendmodule\n", true).rc, 0);
}

// The empty `else` of an assertion silences its failure (IEEE 1800-2017
// 16.3): it is kept, where every other empty statement is dropped.
TEST(PassesTransformation_ModuleFlattener, assert_empty_else)
{
    const auto r = flatten_design("module c(input logic a, b);\n"
                                  "  always_comb assert (a == b) else;\n"
                                  "  always_comb assert (a != b);\n"
                                  "endmodule\n"
                                  "module t(input logic a, b);\n"
                                  "  c u (.a(a), .b(b));\n"
                                  "endmodule\n",
                                  true);
    ASSERT_EQ(r.rc, 0);
    EXPECT_NE(r.text.find("assert(u_a == u_b)\n    else begin\n    end"), std::string::npos)
        << r.text;
    EXPECT_NE(r.text.find("assert(u_a != u_b);"), std::string::npos) << r.text;
}

// A do-while runs its body before the first test, and a continue goes on to
// the test (IEEE 1800-2017 §12.7.5, §12.8): f(0) is 1, f(2) stops at the
// continue of k == 2, f(20) at the break of k == 9.
TEST(PassesTransformation_ModuleFlattener, do_while_runs_body_first)
{
    const auto r = flatten_design("module t(output logic [7:0] y0, y2, y20);\n"
                                  "  function automatic int f(input int n);\n"
                                  "    int k;\n"
                                  "    k = 0;\n"
                                  "    do begin\n"
                                  "      k = k + 1;\n"
                                  "      if (k == 2) continue;\n"
                                  "      if (k == 9) break;\n"
                                  "    end while (k < n);\n"
                                  "    return k;\n"
                                  "  endfunction\n"
                                  "  localparam int P0 = f(0);\n"
                                  "  localparam int P2 = f(2);\n"
                                  "  localparam int P20 = f(20);\n"
                                  "  assign y0 = P0;\n"
                                  "  assign y2 = P2;\n"
                                  "  assign y20 = P20;\n"
                                  "endmodule\n",
                                  true);
    ASSERT_EQ(r.rc, 0);
    EXPECT_NE(r.text.find("assign y0 = 1;"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("assign y2 = 2;"), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("assign y20 = 9;"), std::string::npos) << r.text;
}

// A do-while that does not fold is written back: a single statement on a
// line of its own, a block with the test on its `end` line, and the null
// statement, which is no empty loop to remove — it runs its test.
TEST(PassesTransformation_ModuleFlattener, do_while_written_back)
{
    const auto r = flatten_design("module t(input logic clk, input logic [7:0] a,\n"
                                  "         output logic [7:0] y, output logic z);\n"
                                  "  always_ff @(posedge clk) begin\n"
                                  "    logic [7:0] i;\n"
                                  "    i = a;\n"
                                  "    do i = i - 8'd1; while (i > 8'd3);\n"
                                  "    do begin i = i + 8'd2; end while (i < a);\n"
                                  "    y <= i;\n"
                                  "  end\n"
                                  "  always_comb begin\n"
                                  "    z = a[0];\n"
                                  "    do ; while (a[1]);\n"
                                  "  end\n"
                                  "endmodule\n",
                                  true);
    ASSERT_EQ(r.rc, 0);
    EXPECT_NE(r.text.find("    do\n      i = i - 8'd1;\n    while(i>8'd3);\n"), std::string::npos)
        << r.text;
    EXPECT_NE(r.text.find("    do begin\n      i = i + 8'd2;\n    end while(i<a);\n"),
              std::string::npos)
        << r.text;
    EXPECT_NE(r.text.find("    do; while(a[1]);\n"), std::string::npos) << r.text;
}

// The condition of a do-while is self-determined, as the one of a while
// (IEEE 1800-2017 §11.6.1): 8'd255 + 8'd1 folds to 8'd0, not to 256.
TEST(PassesTransformation_ModuleFlattener, do_while_condition_self_determined)
{
    const auto r = flatten_design("module t(input logic clk, input logic [7:0] a,\n"
                                  "         output logic [7:0] y);\n"
                                  "  always_ff @(posedge clk) begin\n"
                                  "    logic [7:0] i;\n"
                                  "    i = a;\n"
                                  "    do i = i - 8'd1; while (8'd255 + 8'd1);\n"
                                  "    y <= i;\n"
                                  "  end\n"
                                  "endmodule\n",
                                  true);
    ASSERT_EQ(r.rc, 0);
    EXPECT_NE(r.text.find("      i = i - 8'd1;\n    while(8'd0);\n"), std::string::npos) << r.text;
}

// A break in a do-while is the do-while's (IEEE 1800-2017 §12.8): the for
// around it, which owns no jump, unrolls.
TEST(PassesTransformation_ModuleFlattener, do_while_owns_its_break)
{
    const auto r = flatten_design("module t(input logic [7:0] a, output logic [7:0] y);\n"
                                  "  always_comb begin\n"
                                  "    logic [7:0] k;\n"
                                  "    y = 8'd0;\n"
                                  "    for (int j = 0; j < 2; j++) begin\n"
                                  "      k = a + 8'(j);\n"
                                  "      do begin\n"
                                  "        k = k - 8'd1;\n"
                                  "        if (k == 8'd3) break;\n"
                                  "      end while (k > 8'd0);\n"
                                  "      y = y + k;\n"
                                  "    end\n"
                                  "  end\n"
                                  "endmodule\n",
                                  true);
    ASSERT_EQ(r.rc, 0);
    EXPECT_EQ(r.text.find("for("), std::string::npos) << r.text;
    EXPECT_NE(r.text.find("    k = a + 8'sd1;\n    do begin\n      k = k - 8'd1;\n"
                          "      if(k == 8'd3)\n        break;\n    end while(k>8'd0);\n"),
              std::string::npos)
        << r.text;
}
