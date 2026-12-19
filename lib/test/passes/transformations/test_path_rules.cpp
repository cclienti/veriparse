// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include "../../helpers/helpers.hpp"

#include <veriparse/AST/nodes.hpp>
#include <veriparse/generators/verilog_generator.hpp>
#include <veriparse/logger/logger.hpp>
#include <veriparse/parser/verilog.hpp>
#include <veriparse/passes/analysis/module.hpp>
#include <veriparse/passes/analysis/unique_declaration.hpp>
#include <veriparse/passes/transformations/default_resolution.hpp>
#include <veriparse/passes/transformations/module_flattener.hpp>
#include <veriparse/passes/transformations/name_resolution.hpp>
#include <veriparse/passes/transformations/path_rules.hpp>

#include <gtest/gtest.h>

#include <memory>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace Veriparse;
using Passes::Transformations::PathVerdict;

// The hierarchical paths that are read and those that are refused (ADR-0030
// §2, §3 and §11), one row for each form: the table is the rule as a design
// meets it.
namespace
{

struct Flattened
{
    int rc = 1;
    std::string verilog; ///< on one line, single spaces
    std::string log;
};

Flattened flatten(const std::string &text)
{
    Flattened result;
    auto oss = std::make_shared<std::ostringstream>();
    Logger::remove_all_sinks();
    Logger::add_stream_sink(oss);

    Parser::Verilog verilog;
    verilog.set_sv_mode(true);
    std::istringstream stream(text);
    if(verilog.parse(stream) == 0 && verilog.get_source()) {
        const std::vector<AST::Node::Ptr> sources{verilog.get_source()};
        if(Passes::Transformations::NameResolution().run_design(sources) == 0 &&
           Passes::Transformations::DefaultResolution(true).run_design(sources) == 0) {
            Passes::Analysis::Module::ModulesMap modules;
            Passes::Analysis::Module::get_module_dictionary(verilog.get_source(), modules);
            Passes::Transformations::ModuleFlattener flattener(AST::ParamArg::ListPtr(), modules);
            Passes::Analysis::UniqueDeclaration::seed(0);
            result.rc = flattener.run(modules["top"]);
            if(result.rc == 0) {
                result.verilog = std::regex_replace(
                    Generators::VerilogGenerator().render(modules["top"]), std::regex("\\s+"), " ");
            }
        }
    }

    Logger::flush();
    Logger::remove_all_sinks();
    result.log = oss->str();
    return result;
}

struct Row
{
    PathVerdict verdict;
    /// The path as written, and the name a refusal is about.
    std::string written;
    std::string name;
    /// The module `ch`, instantiated as `u` in `top`, or nothing.
    std::string child;
    /// The body of `top`, which has an input `x` and an output `q`.
    std::string body;
    /// For a path that is read: what the output holds.
    std::string output;
};

const std::string process = "always_comb begin : p logic [7:0] t; t = x;\n"
                            "  begin : n logic [7:0] u; u = t; end end\n";
const std::string structure = "struct packed { logic [3:0] hi; logic [3:0] lo; }";
const std::string child_head = "module ch(input logic [7:0] a, output logic [7:0] y);\n";

const std::vector<Row> rows = {
    // --- Written in the module that declares what it reads ---
    {PathVerdict::declaration, "s.hi", "", "", structure + " s; assign s = x; assign q = s.hi;",
     "assign q = s[7:4];"},
    {PathVerdict::declaration, "g.s.hi", "", "",
     "if (1) begin : g " + structure + " s; assign s = x; end assign q = g.s.hi;", ""},
    {PathVerdict::return_value, "make.hi", "", "",
     "function automatic " + structure +
         " make(input logic [3:0] hi, input logic [3:0] lo);\n"
         "  make.hi = hi; make.lo = lo; endfunction\n"
         "assign q = make(x[3:0], x[7:4]);",
     "make[7:4] = hi;"},
    {PathVerdict::generate_block, "g.w", "", "",
     "if (1) begin : g logic [7:0] w; assign w = x; end assign q = g.w;", "assign q = g__w;"},
    {PathVerdict::generate_block, "g.h.w", "", "",
     "if (1) begin : g if (1) begin : h logic [7:0] w; assign w = x; end end assign q = g.h.w;",
     "assign q = h__w;"},
    {PathVerdict::generate_block, "top.g.w", "", "",
     "if (1) begin : g logic [7:0] w; assign w = x; end assign q = top.g.w;", ""},
    {PathVerdict::process_block, "p.t", "", "", process + "assign q = p.t;", "assign q = p.t;"},
    {PathVerdict::own_block, "blk.t", "", "",
     "always_comb begin : blk logic [7:0] t; t = x; q = blk.t; end", "q = t;"},
    {PathVerdict::own_block, "blk.s.hi", "", "",
     "always_comb begin : blk " + structure + " s; s = x; q = blk.s.hi; end", "q = s[7:4];"},

    {PathVerdict::into_procedural_code, "put.v", "put", "",
     "task put(input logic [7:0] v); endtask always_comb put(x); assign q = put.v;", ""},
    {PathVerdict::into_procedural_code, "f.t", "f", "",
     "function [7:0] f(input [7:0] v); reg [7:0] t; begin t = v; f = t; end endfunction\n"
     "assign q = f(x) ^ f.t;",
     ""},
    {PathVerdict::into_procedural_code, "p.n.u", "n", "", process + "assign q = p.n.u;", ""},
    {PathVerdict::into_procedural_code, "g.p.t", "p", "",
     "if (1) begin : g " + process + "end assign q = g.p.t;", ""},
    {PathVerdict::into_procedural_code, "top.p.t", "p", "", process + "assign q = top.p.t;", ""},
    {PathVerdict::member_of_a_process_local, "p.s.hi", "s", "",
     "always_comb begin : p " + structure + " s; s = x; end assign q = p.s.hi;", ""},
    {PathVerdict::hidden_in_unnamed_generate, "p.t", "p", "",
     "if (1) begin " + process + "end assign q = p.t;", ""},
    {PathVerdict::hidden_in_unnamed_generate, "g.h.w", "h", "",
     "if (1) begin : g if (1) begin if (1) begin : h logic [7:0] w; assign w = x; end end end\n"
     "assign q = g.h.w;",
     ""},

    // --- A label after an instance, from another module ---
    {PathVerdict::instance_generate_block, "u.g.w", "",
     child_head + "  if (1) begin : g logic [7:0] w; assign w = a; assign y = w; end\nendmodule\n",
     "assign q = u.g.w;", "assign q = u_g__w;"},
    {PathVerdict::instance_procedural_code, "u.blk.t", "blk",
     child_head + "  always_comb begin : blk logic [7:0] t; t = a; y = t; end\nendmodule\n",
     "assign q = u.blk.t;", ""},
    {PathVerdict::instance_procedural_code, "u.put.v", "put",
     child_head +
         "  task put(input logic [7:0] v); y = v; endtask\n  always_comb put(a);\nendmodule\n",
     "assign q = u.put.v;", ""},
    {PathVerdict::instance_hidden_in_unnamed_generate, "u.blk.t", "blk",
     child_head +
         "  if (1) begin always_comb begin : blk logic [7:0] t; t = a; y = t; end end\nendmodule\n",
     "assign q = u.blk.t;", ""},
    {PathVerdict::instance_member, "u.s.hi", "s",
     child_head + "  " + structure + " s;\n  assign s = a;\n  assign y = s;\nendmodule\n",
     "assign q = u.s.hi;", ""},
    {PathVerdict::instance_unknown, "u.h.w", "h",
     child_head +
         "  if (1) begin : g if (1) begin : h logic [7:0] w; assign w = a; assign y = w; end end\n"
         "endmodule\n",
     "assign q = u.h.w;", ""},
};

// The verdicts no row can show: one is the absence of a rule, the other needs
// an instance the flattening keeps.
const std::set<PathVerdict> not_shown = {
    PathVerdict::not_of_the_module,
    PathVerdict::instance_declaration,
};

} // namespace

TEST(PassesTransformation_PathRules, table)
{
    for(const Row &row : rows) {
        const bool through_instance = !row.child.empty();
        const auto r =
            flatten(row.child + "module top(input logic [7:0] x, output logic [7:0] q);\n" +
                    (through_instance ? "logic [7:0] y; ch u (.a(x), .y(y));\n" : "") + row.body +
                    "\nendmodule\n");
        if(Passes::Transformations::is_refused(row.verdict)) {
            EXPECT_NE(r.rc, 0) << row.written;
            const std::string error = Passes::Transformations::path_error(
                row.verdict, row.written, row.name, through_instance ? "u" : "");
            EXPECT_NE(r.log.find(error), std::string::npos) << row.written << "\n" << r.log;
        } else {
            EXPECT_EQ(r.rc, 0) << row.written << "\n" << r.log;
            EXPECT_NE(r.verilog.find(row.output), std::string::npos) << row.written << "\n"
                                                                     << r.verilog;
        }
    }
}

// A verdict without a row is a rule nothing states.
TEST(PassesTransformation_PathRules, every_verdict_has_a_row)
{
    std::set<PathVerdict> shown = not_shown;
    for(const Row &row : rows) {
        shown.insert(row.verdict);
    }
    for(const PathVerdict verdict : Passes::Transformations::path_verdicts) {
        EXPECT_EQ(shown.count(verdict), 1u) << static_cast<int>(verdict);
    }
}

// A refused verdict has an error to report, and one that is read has none.
TEST(PassesTransformation_PathRules, errors)
{
    for(const PathVerdict verdict : Passes::Transformations::path_verdicts) {
        const std::string error = Passes::Transformations::path_error(verdict, "a.b", "a", "u");
        EXPECT_EQ(error.empty(), !Passes::Transformations::is_refused(verdict))
            << static_cast<int>(verdict);
    }
}
