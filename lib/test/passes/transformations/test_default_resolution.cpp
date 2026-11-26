// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include "../../helpers/helpers.hpp"
#include <veriparse/parser/verilog.hpp>
#include <veriparse/importers/yaml_importer.hpp>
#include <veriparse/passes/transformations/default_resolution.hpp>
#include <veriparse/passes/transformations/name_resolution.hpp>
#include <veriparse/generators/verilog_generator.hpp>
#include <veriparse/logger/logger.hpp>
#include <gtest/gtest.h>
#include <sstream>

using namespace Veriparse;

static TestHelpers test_helpers("lib/test/passes/transformations/testcases/");

#define TEST_CORE_MODE(sv_mode, source_filename)                                                   \
    ENABLE_LOGGER;                                                                                 \
                                                                                                   \
    Parser::Verilog verilog;                                                                       \
    verilog.set_sv_mode(sv_mode);                                                                  \
    verilog.parse(source_filename);                                                                \
    AST::Node::Ptr source = verilog.get_source();                                                  \
    ASSERT_TRUE(source != nullptr);                                                                \
                                                                                                   \
    /* apply the transformation */                                                                 \
    Passes::Transformations::DefaultResolution resolution(sv_mode);                                \
    ASSERT_EQ(0, resolution.run(source));                                                          \
    ASSERT_AST_IS_TREE(source); /* pass output must stay a proper tree */                          \
    test_helpers.render_node_to_verilog_file(source, test_string + ".v");                          \
    test_helpers.render_node_to_yaml_file(source, test_string + ".yaml");                          \
    test_helpers.render_node_to_dot_file(source, test_string + ".dot");                            \
                                                                                                   \
    /* load the reference */                                                                       \
    std::string test_ref_suffix = "refs/default_resolution_";                                      \
    std::string ref_filename = test_ref_suffix + test_name;                                        \
    AST::Node::Ptr source_ref =                                                                    \
        Importers::YAMLImporter().import(test_helpers.get_yaml_filename(ref_filename).c_str());    \
    ASSERT_TRUE(source_ref != nullptr);                                                            \
                                                                                                   \
    /* Check the resolved AST against the reference */                                             \
    ASSERT_TRUE(source_ref->is_equal(*source, false))

#define TEST_CORE_SV TEST_CORE_MODE(true, test_helpers.get_sv_filename(test_name))
#define TEST_CORE_VERILOG TEST_CORE_MODE(false, test_helpers.get_verilog_filename(test_name))

// Illegal-input cases: the pass must reject the source (non-zero), no golden.
#define TEST_ERROR_SV                                                                              \
    ENABLE_LOGGER;                                                                                 \
                                                                                                   \
    Parser::Verilog verilog;                                                                       \
    verilog.set_sv_mode(true);                                                                     \
    verilog.parse(test_helpers.get_sv_filename(test_name));                                        \
    AST::Node::Ptr source = verilog.get_source();                                                  \
    ASSERT_TRUE(source != nullptr);                                                                \
                                                                                                   \
    Passes::Transformations::DefaultResolution resolution(true);                                   \
    ASSERT_NE(0, resolution.run(source))

// Implicit data types on variables, parameters (§6.20.2 carve-out),
// nets, and subroutine returns/args.
TEST(PassesTransformation_DefaultResolution, default_resolution0) { TEST_CORE_SV; }
// ANSI ports with explicit directions: §23.2.2.3 kind rules.
TEST(PassesTransformation_DefaultResolution, default_resolution1) { TEST_CORE_SV; }
// Per-module `default_nettype scoping.
TEST(PassesTransformation_DefaultResolution, default_resolution2) { TEST_CORE_SV; }
// Non-ANSI: unbacked direction declarations resolve, backed ones stay.
TEST(PassesTransformation_DefaultResolution, default_resolution3) { TEST_CORE_SV; }
// Interface: ports resolve like a module's; interface ports of a module
// stay untouched.
TEST(PassesTransformation_DefaultResolution, default_resolution4) { TEST_CORE_SV; }
// The §23.2.2.3 mh examples that parse (ADR-0012 §3): first-port inout
// default, direction inheritance, kind rules, per the LRM's comments.
TEST(PassesTransformation_DefaultResolution, default_resolution_mh0) { TEST_CORE_SV; }
// Old-style task/function formals are variables (§13.3/§13.4): the port
// rules stop at the subroutine boundary — no net kind, no `none error.
TEST(PassesTransformation_DefaultResolution, default_resolution_tf0) { TEST_CORE_SV; }
// Effective subroutine lifetime (§13.3.1/§13.4.2): own if stated, else the
// enclosing declaration's, else static.
TEST(PassesTransformation_DefaultResolution, default_resolution_lifetime0) { TEST_CORE_SV; }
// The same rule through an interface: §13.3.1 names interfaces alongside
// modules and packages as the enclosing declarations a subroutine inherits.
TEST(PassesTransformation_DefaultResolution, default_resolution_lifetime1) { TEST_CORE_SV; }
// `default_nettype none: an implicit net is a hard error (§22.8).
TEST(PassesTransformation_DefaultResolution, default_resolution_none0) { TEST_ERROR_SV; }
// Verilog mode: net kinds resolve, implicit types stay (1364 in, 1364 out).
TEST(PassesTransformation_DefaultResolution, default_resolution_verilog0) { TEST_CORE_VERILOG; }
// Verilog mode has no subroutine `static` keyword: the resolution must not
// stamp one, or the output stops being 1364-2005.
TEST(PassesTransformation_DefaultResolution, default_resolution_verilog1) { TEST_CORE_VERILOG; }

// IEEE 1800-2017 6.10 implicit nets: NameResolution declares one for each
// undeclared identifier of a port connection or a continuous assignment's
// left-hand side; DefaultResolution gives it the default net type.
namespace
{

const char *const kSub = "module sub(input a, output y); assign y = ~a; endmodule\n";

struct Resolved
{
    int name_rc = 1;
    int default_rc = 1;
    std::string text; // the rendered design, when both passes succeed
};

Resolved resolve_design(const std::string &text, bool sv_mode = false)
{
    Resolved result;
    Parser::Verilog verilog;
    verilog.set_sv_mode(sv_mode);
    std::istringstream stream(std::string(kSub) + text);
    if(verilog.parse(stream) != 0 || !verilog.get_source()) {
        return result;
    }
    const std::vector<AST::Node::Ptr> sources{verilog.get_source()};
    result.name_rc = Passes::Transformations::NameResolution().run_design(sources);
    if(result.name_rc != 0) {
        return result;
    }
    result.default_rc = Passes::Transformations::DefaultResolution(sv_mode).run_design(sources);
    if(result.default_rc == 0) {
        result.text = Generators::VerilogGenerator().render(verilog.get_source());
    }
    return result;
}

std::size_t count_of(const std::string &text, const std::string &what)
{
    std::size_t count = 0;
    for(auto at = text.find(what); at != std::string::npos; at = text.find(what, at + 1)) {
        ++count;
    }
    return count;
}

} // namespace

TEST(PassesTransformation_ImplicitNet, connection)
{
    const auto r = resolve_design("module t(input a, output y);\n"
                                  "  sub u0(.a(a), .y(mid));\n"
                                  "  sub u1(.a(mid), .y(y));\n"
                                  "endmodule\n");
    ASSERT_EQ(r.default_rc, 0);
    EXPECT_EQ(count_of(r.text, "wire mid;"), 1u) << r.text;
    EXPECT_LT(r.text.find("wire mid;"), r.text.find("sub u0")) << r.text;
}

// 6.10 covers an identifier used anywhere in the port connection list, not
// only a connection that is a bare name.
TEST(PassesTransformation_ImplicitNet, connection_nested)
{
    const auto r = resolve_design("module t(input [1:0] a, output y);\n"
                                  "  sub u0(.a(a[0]), .y(m0));\n"
                                  "  sub u1(.a({m0}), .y(y));\n"
                                  "endmodule\n");
    ASSERT_EQ(r.default_rc, 0);
    EXPECT_EQ(count_of(r.text, "wire m0;"), 1u) << r.text;
}

// The left-hand side of a continuous assignment: the assigned names, a
// concatenation's members included.
TEST(PassesTransformation_ImplicitNet, assign_lhs)
{
    const auto r = resolve_design("module t(input [1:0] a, output y);\n"
                                  "  assign {p, q} = a;\n"
                                  "  assign z = p ^ q;\n"
                                  "  sub u1(.a(z), .y(y));\n"
                                  "endmodule\n");
    ASSERT_EQ(r.default_rc, 0);
    EXPECT_EQ(count_of(r.text, "wire p;"), 1u) << r.text;
    EXPECT_EQ(count_of(r.text, "wire q;"), 1u) << r.text;
    EXPECT_EQ(count_of(r.text, "wire z;"), 1u) << r.text;
}

TEST(PassesTransformation_ImplicitNet, default_nettype)
{
    const auto r = resolve_design("`default_nettype tri\n"
                                  "module t(input wire a, output wire y);\n"
                                  "  sub u0(.a(a), .y(mid));\n"
                                  "  assign y = mid;\n"
                                  "endmodule\n");
    ASSERT_EQ(r.default_rc, 0);
    EXPECT_EQ(count_of(r.text, "tri mid;"), 1u) << r.text;
}

TEST(PassesTransformation_ImplicitNet, default_nettype_none)
{
    ENABLE_LOGGER;
    const auto r = resolve_design("`default_nettype none\n"
                                  "module t(input wire a, output wire y);\n"
                                  "  sub u0(.a(a), .y(mid));\n"
                                  "  assign y = mid;\n"
                                  "endmodule\n");
    EXPECT_EQ(r.name_rc, 0);
    EXPECT_NE(r.default_rc, 0);
}

// 6.5: declared before use, apart from implicit nets -- which the later
// declaration would then redeclare.
TEST(PassesTransformation_ImplicitNet, declared_after_use)
{
    ENABLE_LOGGER;
    const auto r = resolve_design("module t(input a, output y);\n"
                                  "  sub u0(.a(a), .y(mid));\n"
                                  "  wire mid;\n"
                                  "  sub u1(.a(mid), .y(y));\n"
                                  "endmodule\n");
    EXPECT_NE(r.name_rc, 0);
}

// Names that are declared -- explicitly, as non-ANSI ports, as parameters --
// get no implicit net.
TEST(PassesTransformation_ImplicitNet, declared_names)
{
    const auto r = resolve_design("module t(a, y);\n"
                                  "  input a;\n"
                                  "  output y;\n"
                                  "  localparam K = 1'b1;\n"
                                  "  wire mid;\n"
                                  "  sub u0(.a(a), .y(mid));\n"
                                  "  sub u1(.a(mid & K), .y(y));\n"
                                  "endmodule\n");
    ASSERT_EQ(r.default_rc, 0);
    EXPECT_EQ(count_of(r.text, "wire mid;"), 1u) << r.text;
    EXPECT_EQ(count_of(r.text, "\n  wire a;"), 0u) << r.text; // `input wire a;` is the port
    EXPECT_EQ(count_of(r.text, "\n  wire K;"), 0u) << r.text;
}

// An interface instance connected to an interface port is a declared name,
// not an implicit net.
TEST(PassesTransformation_ImplicitNet, interface_instance)
{
    const auto r = resolve_design("interface bus_if; logic v; endinterface\n"
                                  "module user(bus_if b); endmodule\n"
                                  "module t;\n"
                                  "  bus_if bus();\n"
                                  "  user u(.b(bus));\n"
                                  "endmodule\n",
                                  /*sv_mode*/ true);
    ASSERT_EQ(r.default_rc, 0);
    EXPECT_EQ(count_of(r.text, " bus;"), 0u) << r.text;
}

// 6.10: a reference in a generate block declares the net in that block.
TEST(PassesTransformation_ImplicitNet, generate_block)
{
    const auto r = resolve_design("module t(input [1:0] a, output [1:0] y);\n"
                                  "  genvar g;\n"
                                  "  generate\n"
                                  "  for (g = 0; g < 2; g = g + 1) begin : gb\n"
                                  "    sub u0(.a(a[g]), .y(m));\n"
                                  "    sub u1(.a(m), .y(y[g]));\n"
                                  "  end\n"
                                  "  endgenerate\n"
                                  "endmodule\n");
    ASSERT_EQ(r.default_rc, 0);
    EXPECT_EQ(count_of(r.text, "wire m;"), 1u) << r.text;
    EXPECT_GT(r.text.find("wire m;"), r.text.find("begin: gb")) << r.text;
}

// A generate region is no scope (27.3): a reference inside it and one
// after it name the same implicit net, declared once in the module.
TEST(PassesTransformation_ImplicitNet, generate_region)
{
    const auto r = resolve_design("module t(input a, output y);\n"
                                  "  generate\n"
                                  "    sub u0(.a(a), .y(m));\n"
                                  "  endgenerate\n"
                                  "  sub u1(.a(m), .y(y));\n"
                                  "endmodule\n");
    ASSERT_EQ(r.default_rc, 0);
    EXPECT_EQ(count_of(r.text, "wire m;"), 1u) << r.text;
    EXPECT_LT(r.text.find("wire m;"), r.text.find("generate")) << r.text;
}

// What a generate region declares belongs to the enclosing module (27.3):
// connected after the region, it is a declared name, not an implicit net.
TEST(PassesTransformation_ImplicitNet, generate_region_declaration)
{
    const auto r = resolve_design("module t(input i, output o);\n"
                                  "  generate\n"
                                  "    wire w;\n"
                                  "    assign w = i;\n"
                                  "  endgenerate\n"
                                  "  sub u(.a(w), .y(o));\n"
                                  "endmodule\n");
    ASSERT_EQ(r.name_rc, 0);
    ASSERT_EQ(r.default_rc, 0);
    EXPECT_EQ(count_of(r.text, "wire w;"), 1u) << r.text;
}

TEST(PassesTransformation_ImplicitNet, generate_region_interface_instance)
{
    const auto r = resolve_design("interface bus_if; logic v; endinterface\n"
                                  "module user(bus_if b); endmodule\n"
                                  "module t;\n"
                                  "  generate\n"
                                  "    bus_if bus();\n"
                                  "  endgenerate\n"
                                  "  user u(.b(bus));\n"
                                  "endmodule\n",
                                  /*sv_mode*/ true);
    ASSERT_EQ(r.name_rc, 0);
    ASSERT_EQ(r.default_rc, 0);
    EXPECT_EQ(count_of(r.text, " bus;"), 0u) << r.text;
}

// 6.5 across a region boundary: used before the region declares it.
TEST(PassesTransformation_ImplicitNet, generate_region_declared_after_use)
{
    ENABLE_LOGGER;
    const auto r = resolve_design("module t(input a, output y);\n"
                                  "  sub u0(.a(a), .y(mid));\n"
                                  "  generate\n"
                                  "    wire mid;\n"
                                  "  endgenerate\n"
                                  "  sub u1(.a(mid), .y(y));\n"
                                  "endmodule\n");
    EXPECT_NE(r.name_rc, 0);
}

// `for (genvar i = ...)` is parsed with no declaration of i: the loop
// variable must not become a net.
TEST(PassesTransformation_ImplicitNet, inline_genvar)
{
    const auto r = resolve_design("module t(input [1:0] a, output [1:0] y);\n"
                                  "  generate\n"
                                  "  for (genvar i = 0; i < 2; i = i + 1) begin : gb\n"
                                  "    sub u0(.a(a[i]), .y(y[i]));\n"
                                  "  end\n"
                                  "  endgenerate\n"
                                  "endmodule\n",
                                  /*sv_mode*/ true);
    ASSERT_EQ(r.default_rc, 0);
    EXPECT_EQ(r.text.find(" i;"), std::string::npos) << r.text;
}
