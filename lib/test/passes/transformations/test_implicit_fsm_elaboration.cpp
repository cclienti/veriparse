// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include "../../helpers/helpers.hpp"

#include <veriparse/passes/transformations/implicit_fsm_elaboration.hpp>
#include <veriparse/passes/transformations/hier_call_resolution.hpp>
#include <veriparse/passes/transformations/name_resolution.hpp>
#include <veriparse/passes/transformations/package_inliner.hpp>
#include <veriparse/passes/transformations/scope_resolution.hpp>
#include <veriparse/passes/analysis/module.hpp>
#include <veriparse/importers/yaml_importer.hpp>
#include <veriparse/parser/verilog.hpp>
#include <veriparse/AST/nodes.hpp>
#include <veriparse/passes/transformations/expression_evaluation.hpp>
#include <gtest/gtest.h>

using namespace Veriparse;

static TestHelpers test_helpers("lib/test/passes/transformations/testcases/");

#define TEST_CORE_SV_WITH(OPTIONS)                                                                 \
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
    test_helpers.render_node_to_verilog_file(module, test_string + "_before.v");                   \
    ASSERT_EQ(0, Passes::Transformations::ScopeResolution().run(module));                          \
    ASSERT_EQ(                                                                                     \
        0,                                                                                         \
        Passes::Transformations::ImplicitFsmElaboration(nullptr, nullptr, OPTIONS).run(module));   \
    ASSERT_AST_IS_TREE(module); /* pass output must stay a proper tree */                          \
    test_helpers.render_node_to_verilog_file(module, test_string + ".v");                          \
    test_helpers.render_node_to_yaml_file(module, test_string + ".yaml");                          \
                                                                                                   \
    std::string test_ref_suffix = "refs/implicit_fsm_";                                            \
    const std::string ref_filename = test_ref_suffix + test_name;                                  \
    AST::Node::Ptr module_ref =                                                                    \
        Importers::YAMLImporter().import(test_helpers.get_yaml_filename(ref_filename).c_str());    \
    ASSERT_TRUE(module_ref != nullptr);                                                            \
                                                                                                   \
    ASSERT_TRUE(module_ref->is_equal(*module, false))

#define TEST_CORE_SV TEST_CORE_SV_WITH(Passes::Transformations::FsmOptions())

// The same under --fsm-merge.
#define TEST_CORE_MERGE_SV TEST_CORE_SV_WITH(Passes::Transformations::FsmOptions{true})

// Same as TEST_CORE_SV, but the source holds a package beside the module and
// PackageInliner resolves it first — how the tools feed the pass (§26.3).
#define TEST_CORE_PKG_SV                                                                           \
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
    Passes::Analysis::Module::ModulesMap modules_map;                                              \
    Passes::Analysis::Module::get_module_dictionary(source, modules_map);                          \
    ASSERT_TRUE(modules_map.count(test_name) == 1);                                                \
    const auto &module = modules_map[test_name];                                                   \
                                                                                                   \
    test_helpers.render_node_to_verilog_file(module, test_string + "_before.v");                   \
    ASSERT_EQ(0, Passes::Transformations::ScopeResolution().run(module));                          \
    ASSERT_EQ(0, Passes::Transformations::ImplicitFsmElaboration().run(module));                   \
    ASSERT_AST_IS_TREE(module); /* pass output must stay a proper tree */                          \
    test_helpers.render_node_to_verilog_file(module, test_string + ".v");                          \
    test_helpers.render_node_to_yaml_file(module, test_string + ".yaml");                          \
                                                                                                   \
    std::string test_ref_suffix = "refs/implicit_fsm_";                                            \
    const std::string ref_filename = test_ref_suffix + test_name;                                  \
    AST::Node::Ptr module_ref =                                                                    \
        Importers::YAMLImporter().import(test_helpers.get_yaml_filename(ref_filename).c_str());    \
    ASSERT_TRUE(module_ref != nullptr);                                                            \
                                                                                                   \
    ASSERT_TRUE(module_ref->is_equal(*module, false))

// Same as TEST_CORE_SV, but the source holds an interface beside the module
// and NameResolution + HierCallResolution run first — how the tools feed the
// pass a call through an interface port (ADR-0015 §3.1, §5.1).
#define TEST_CORE_IFACE_SV                                                                         \
    ENABLE_LOGGER;                                                                                 \
                                                                                                   \
    Parser::Verilog verilog;                                                                       \
    verilog.set_sv_mode(true);                                                                     \
    verilog.parse(test_helpers.get_sv_filename(test_name));                                        \
    AST::Node::Ptr source = verilog.get_source();                                                  \
    ASSERT_TRUE(source != nullptr);                                                                \
                                                                                                   \
    ASSERT_EQ(0, Passes::Transformations::NameResolution().run(source));                           \
    Passes::Analysis::Module::InterfacesMap interfaces_map;                                        \
    ASSERT_EQ(0, Passes::Analysis::Module::get_interface_dictionary(source, interfaces_map));      \
    ASSERT_EQ(0, Passes::Transformations::HierCallResolution(interfaces_map).run(source));         \
                                                                                                   \
    Passes::Analysis::Module::ModulesMap modules_map;                                              \
    Passes::Analysis::Module::get_module_dictionary(source, modules_map);                          \
    ASSERT_TRUE(modules_map.count(test_name) == 1);                                                \
    const auto &module = modules_map[test_name];                                                   \
                                                                                                   \
    test_helpers.render_node_to_verilog_file(module, test_string + "_before.v");                   \
    ASSERT_EQ(0, Passes::Transformations::ScopeResolution().run(module));                          \
    ASSERT_EQ(0, Passes::Transformations::ImplicitFsmElaboration().run(module));                   \
    ASSERT_AST_IS_TREE(module); /* pass output must stay a proper tree */                          \
    test_helpers.render_node_to_verilog_file(module, test_string + ".v");                          \
    test_helpers.render_node_to_yaml_file(module, test_string + ".yaml");                          \
                                                                                                   \
    std::string test_ref_suffix = "refs/implicit_fsm_";                                            \
    const std::string ref_filename = test_ref_suffix + test_name;                                  \
    AST::Node::Ptr module_ref =                                                                    \
        Importers::YAMLImporter().import(test_helpers.get_yaml_filename(ref_filename).c_str());    \
    ASSERT_TRUE(module_ref != nullptr);                                                            \
                                                                                                   \
    ASSERT_TRUE(module_ref->is_equal(*module, false))

// Same as TEST_ERROR_SV, but names are resolved first, as the tools do, so
// that a member of an interface port is known for one (§6.3).
#define TEST_ERROR_IFACE_SV                                                                        \
    ENABLE_LOGGER;                                                                                 \
                                                                                                   \
    Parser::Verilog verilog;                                                                       \
    verilog.set_sv_mode(true);                                                                     \
    verilog.parse(test_helpers.get_sv_filename(test_name));                                        \
    AST::Node::Ptr source = verilog.get_source();                                                  \
    ASSERT_TRUE(source != nullptr);                                                                \
                                                                                                   \
    ASSERT_EQ(0, Passes::Transformations::NameResolution().run(source));                           \
    Passes::Analysis::Module::InterfacesMap interfaces_map;                                        \
    ASSERT_EQ(0, Passes::Analysis::Module::get_interface_dictionary(source, interfaces_map));      \
    ASSERT_EQ(0, Passes::Transformations::HierCallResolution(interfaces_map).run(source));         \
                                                                                                   \
    Passes::Analysis::Module::ModulesMap modules_map;                                              \
    Passes::Analysis::Module::get_module_dictionary(source, modules_map);                          \
    ASSERT_TRUE(modules_map.count(test_name) == 1);                                                \
    const auto &module = modules_map[test_name];                                                   \
                                                                                                   \
    ASSERT_TRUE(Passes::Transformations::ScopeResolution().run(module) != 0 ||                     \
                Passes::Transformations::ImplicitFsmElaboration().run(module) != 0)

// Same as TEST_ERROR_SV, but the pass receives the parsed modules — how
// an instance's output-port directions become visible (§9.2.2.4).
#define TEST_ERROR_MAP_SV                                                                          \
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
    ASSERT_EQ(0, Passes::Transformations::ScopeResolution().run(module));                          \
    ASSERT_NE(0, Passes::Transformations::ImplicitFsmElaboration(nullptr, &modules_map).run(module))

#define TEST_ERROR_SV                                                                              \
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
    /* An expression that is refused stops the run with IllegalExpression. */                      \
    bool refused = false;                                                                          \
    try {                                                                                          \
        refused = Passes::Transformations::ScopeResolution().run(module) != 0 ||                   \
                  Passes::Transformations::ImplicitFsmElaboration().run(module) != 0;              \
    } catch(const Passes::Transformations::IllegalExpression &) {                                  \
        refused = true;                                                                            \
    }                                                                                              \
    ASSERT_TRUE(refused)

// A straight-line one-shot: three waits become three states plus the hold
// state a one-shot parks in; the preamble is the reset branch with the state
// register going to the first state (ADR-0014 §2, §4, §5.1).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_straight0) { TEST_CORE_SV; }
// The output argument of a static task is one register for all its calls:
// a copy-out reads what the previous call left (ADR-0014 §7.4).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_output0) { TEST_CORE_SV; }
// Two processes never share that register: a static task has one for each
// process, an automatic task one for each call (ADR-0014 §7.4).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_output1) { TEST_CORE_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_output2) { TEST_CORE_SV; }
// Two commits to one register on one path: the first never takes effect
// (ADR-0014 §6).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_straight_err0) { TEST_ERROR_SV; }
// A register read out of reset that the init segment never assigns
// (ADR-0014 §5.1, §6).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_straight_err1) { TEST_ERROR_SV; }
// The chip enable: every wait carries the same `iff en`, and the emission
// gates the case and nothing else — the reset stays outside the enable
// (ADR-0014 §5.3). The golden pins that nesting.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_enable0) { TEST_CORE_SV; }
// Some waits qualified, some bare: almost always an oversight, never
// repaired by guessing (ADR-0014 §5.3).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_enable_err0) { TEST_ERROR_SV; }
// Different `iff` conditions: a state-dependent enable is a separate
// feature, not a variant of this one (ADR-0014 §5.3, §15).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_enable_err1) { TEST_ERROR_SV; }
// The enable reads a process register the init segment never assigns: it
// gates every state including the first out of reset, so the register would
// come up undefined — invisible to a 2-state cosim, caught structurally
// (ADR-0014 §5.1, §5.3, §6).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_enable_err2) { TEST_ERROR_SV; }
// An if/else with cut points in both arms, unequal lengths: the fork spends
// no state of its own, each arm's last state transitions to the same merge
// state, and a cut-point-free branch in the merge segment stays a plain
// conditional inside the action (ADR-0014 §4, §C.3).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_branch0) { TEST_CORE_SV; }
// An if with no else holding a cut point: the missing else is the
// fall-through path, taking the merge segment in zero extra cycles
// (ADR-0014 §4, §C.4).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_branch1) { TEST_CORE_SV; }
// A case with a multi-value arm, no default and cut points in the arms:
// one leg per arm, guarded by the disjunction of its matches; the no-match
// path falls through past the endcase under every match negated
// (ADR-0014 §4, §C.3, §C.4).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_case0) { TEST_CORE_SV; }
// Two commits on one runtime path — one in a branch arm, one past the
// merge: the else path commits twice even though the if path is fine
// (ADR-0014 §6).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_branch_err0) { TEST_ERROR_SV; }
// A cut point inside a branch before the first wait: the state out of reset
// would be input-dependent — the reset branch cannot fork (ADR-0014 §5.1).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_branch_err1) { TEST_ERROR_SV; }
// A register written in only one arm and read past the merge: defined-ness
// is the intersection over incoming paths, not the union (ADR-0014 §5.1,
// §6).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_branch_err2) { TEST_ERROR_SV; }
// casez in a marked process: wildcard matching is not lowered yet, rejected
// rather than mis-compiled as exact equality (ADR-0014 §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_case_err0) { TEST_ERROR_SV; }
// Two default arms in a forking case: the grammar admits it, IEEE 1800-2017
// §12.5 forbids it in prose, and the guard construction has no condition to
// give the second one — rejected, not crashed on (ADR-0014 §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_case_err1) { TEST_ERROR_SV; }
// A case item with x/z bits in a forking case: item matching is case
// equality (IEEE 1800-2017 §12.5) but the fork guard is built with `==`,
// which such an item can never satisfy — rejected rather than silently
// never taken (ADR-0014 §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_case_err2) { TEST_ERROR_SV; }
// The preamble reads a process register: the entry store out of reset holds
// nothing — even its own '<=' commits only at the edge — so the read is of
// an uninitialised value the reset branch would then replay every reset
// cycle (ADR-0014 §5.1, §6).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_straight_err2) { TEST_ERROR_SV; }
// A branch in the preamble, even without a cut point: the reset branch
// loads constants once, and a conditional there makes the reset value
// input-dependent and re-evaluated on every reset cycle — unlike the source
// initial, which evaluates it exactly once (ADR-0014 §5.1).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_branch_err3) { TEST_ERROR_SV; }
// The §7.3 wait-state idiom: `while (!start) @(posedge clk);` is one state
// holding itself while !start — the back-edge is a self-loop, the exit the
// bare else.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_while0) { TEST_CORE_SV; }
// A rolled repeat with a folded count (§7.2): one state, the shared
// countdown loaded to N-1 by the entering segment, decremented on the lap,
// exited at zero.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_repeat0) { TEST_CORE_SV; }
// repeat (1) rolled: a single pass needs no countdown at all — the body
// runs once, inline (§7.2).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_repeat1) { TEST_CORE_SV; }
// A non-constant repeat count under the mark: IEEE §12.7.2 evaluates the
// count once on entry, so the countdown captures it there, sized to the
// count signal's declared width, and a zero count skips the state through
// the entry guard.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_repeat2) { TEST_CORE_SV; }
// The same count without the mark: rolled is opt-in, so a bounded loop the
// unroller could not flatten refuses rather than change the state count in
// silence (§7.2, §8).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_repeat_err4) { TEST_ERROR_SV; }
// §6.2 decoded outputs: module-level = splits into an always_comb over the
// state register — the arriving convention, init values as comb reset and
// default, the hold arm carrying the final segment's values.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_decode0) { TEST_CORE_SV; }
// A cut-point-free fork carrying a decoded write joins the path cover, and
// the rejoined arrivals form the guarded tree in one arm (§6.2).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_decode1) { TEST_CORE_SV; }
// Perpetual machine: §7.3's while spelled with per-lap re-assertion; init,
// wrap and lap arrivals agree at the wait state (§6.2).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_decode2) { TEST_CORE_SV; }
// One signal, one discipline: = and <= on one target (§6.2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_decode_err1) { TEST_ERROR_SV; }
// Totality: a segment that skips a decoded output (§6.2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_decode_err2) { TEST_ERROR_SV; }
// A rolled repeat's lap cannot re-assert (§6.2, §7.3, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_decode_err3) { TEST_ERROR_SV; }
// Stability: the value reads a register its own arriving path commits
// (§6.2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_decode_err4) { TEST_ERROR_SV; }
// Coherency: arrivals from different states disagree (§6.2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_decode_err5) { TEST_ERROR_SV; }
// A decode value reading another decoded output before its assignment
// (§6.2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_decode_err6) { TEST_ERROR_SV; }
// A tree guard reading a raw input: the always_ff sampled it before the
// arrival edge, the arm would re-read it after — measured divergent
// (§6.2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_decode_err7) { TEST_ERROR_SV; }
// Duplicate case items with differing decoded values: first match wins in
// the source, so the later leg is unreachable and the arm keeps the first
// (§6.2, IEEE §12.5).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_decode3) { TEST_CORE_SV; }
// The raw-input rejection is not laundered away by a continuous assign:
// stability looks through user wires to their leaves (§6.2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_decode_err8) { TEST_ERROR_SV; }
// A register committed by another process changes on the arrival edge
// like an input: rejected in a decode value (§6.2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_decode_err9) { TEST_ERROR_SV; }
// An explicit net keyword is a net whatever the data type carries
// (IEEE §23.2.2.3): not a decoded output (§6.2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_decode_err10) { TEST_ERROR_SV; }
// '=' to a name that is not a signal at all — a localparam (§6.2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_decode_err11) { TEST_ERROR_SV; }
// A decoded output taking a conditional value in the init segment: the
// reset value is unconditional (§5.1, §6.2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_decode_err12) { TEST_ERROR_SV; }
// A branch-local temporary named after a decoded output: the alpha
// rename separates them, and what remains is the honest §6.2 refusal —
// the output is not assigned on every path (§6.2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_decode_err13) { TEST_ERROR_SV; }
// §6.2 output encoding: the state bits are the outputs — composed
// {disambiguation, outputs} values, outputs as slices of the register, no
// always_comb, and two states sharing an output vector split on the
// disambiguation bit.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_enc0) { TEST_CORE_SV; }
// Output encoding with a guarded-tree arm: a state bit is one value per
// state (§6.2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_enc_err1) { TEST_ERROR_SV; }
// Output encoding with a non-constant arm value (§6.2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_enc_err2) { TEST_ERROR_SV; }
// Output encoding with no decoded output: the hint is inert (§3, §6.2,
// §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_enc_err3) { TEST_ERROR_SV; }
// A state no path reaches — a constant-zero rolled repeat's body — takes
// the entry vector, like the comb's default arm would have served it
// (§6.2).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_enc1) { TEST_CORE_SV; }
// Output encoding folds nothing: a constant expression is not a literal,
// and the evaluator's sizing is not IEEE §11.8.2's (§6.2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_enc_err4) { TEST_ERROR_SV; }
// The 32-bit composition cap, reached through the bignum path (§3, §6.2,
// §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_enc_err5) { TEST_ERROR_SV; }
// An instance output read by a decode value: driven outside the process,
// it changes on the arrival edge like an input (§6.2, §9, §9.2.2.4).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_decode_err14) { TEST_ERROR_MAP_SV; }
// The same, driven from inside a generate region (§6.2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_decode_err15) { TEST_ERROR_SV; }
// A foreign process's block-local sharing our register's name: driven
// minus declared, so the name does not poison the foreign set (§6.2).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_decode5) { TEST_CORE_SV; }
// A for with a non-constant bound and no mark refuses the same way (§7.2,
// §8).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_for_err3) { TEST_ERROR_SV; }
// A rolled for (§7.2): the author's index register honours init, test and
// step — the init and step commit once per entry/lap, and their values
// substitute forward within their own segment (§6.1), which is when the
// source evaluates the test and the body's first reads.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_for0) { TEST_CORE_SV; }
// An unrolled for whose module-level index is read after the loop
// (§7.2, IEEE 1800-2017 §12.7.1): the index is the loop's register, set
// as each iteration starts, and a break leaves the value of its iteration.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_for_index_after0) { TEST_CORE_SV; }
// The loop of an inlined task whose bound is an argument, its index read
// by code outside the process.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_for_index_after1) { TEST_CORE_SV; }
// An index declared in the task, read after a loop a break can leave: its
// value would be conditional, which only a register of the module takes.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_for_index_err0) { TEST_ERROR_SV; }
// Each find-first loop whose index is read later forks the cycle once for
// each exit: three of them in one cycle pass the most paths a state walks.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_path_limit_err0) { TEST_ERROR_SV; }
// The same before the first wait, where no branch may fork.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_path_limit_err1) { TEST_ERROR_SV; }
// §8: break transitions past the innermost loop, continue takes its
// back-edge — once states are explicit a jump is just an edge.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_jump0) { TEST_CORE_SV; }
// A path through a while body that reaches the head again without crossing
// a cut point: a zero-delay lap (IEEE 1800-2017 §9.2.2.1, ADR-0014 §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_while_err0) { TEST_ERROR_SV; }
// A while with no cut point at all: no static exit, no hardware meaning
// (IEEE 1800-2017 §9.2.2.1, ADR-0014 §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_while_err1) { TEST_ERROR_SV; }
// (* veriparse_no_unroll *) on a loop without a cut point: the hint is
// inert — the loop runs in zero time, there is no state to save (§7.2).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_loop_err0) { TEST_ERROR_SV; }
// break outside any loop the CFG sees: nothing to jump within (§8).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_jump_err0) { TEST_ERROR_SV; }
// A rolled for whose step assigns a different register than its init: the
// construct's contract names one index (§7.2).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_for_err0) { TEST_ERROR_SV; }
// Nested rolled repeats — the 2D-scan shape: each nesting depth owns its
// countdown register (cnt, cnt2, ...), so the inner reload leaves the
// outer's remaining count alone; sequential repeats at one depth still
// share (§7.2, §15).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_repeat5) { TEST_CORE_SV; }
// A break abandoning an inner lap carries that depth's countdown commit
// into the sibling repeat's reload in one segment: the pass's own induced
// commits coalesce blocking-style instead of tripping §6 on a register
// the author never wrote (§6, §7.2).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_repeat6) { TEST_CORE_SV; }
// Three nesting depths (cnt, cnt2, cnt3) with two same-depth siblings
// sharing cnt2 — the width is the max over the depth's counting repeats
// (§7.2, §15).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_repeat7) { TEST_CORE_SV; }
// The outer body ends directly with the inner repeat: the inner exit
// guard, the outer decrement and the inner reload fuse into one action
// (§6, §7.2).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_repeat8) { TEST_CORE_SV; }
// A captured non-constant inner count under a nested outer: the entry
// fork on n != 0, the n-1 load sized to n's declared width (§7.2).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_repeat9) { TEST_CORE_SV; }
// A possibly-zero inner count whose skip leg is the outer body's only
// path without a cut point: the zero-delay lap, with the diagnostic
// naming the repeat skip as the cause (§7.2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_repeat_err3) { TEST_ERROR_SV; }
// Mixed nesting through a counterless layer: a counting repeat inside a
// rolled for inside a counting repeat — the for consumes no repeat depth,
// so the inner countdown must land on cnt2, never share cnt through the
// for (§7.2, §15).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_mixed0) { TEST_CORE_SV; }
// Mixed nesting both ways between the data-dependent and the counted
// forms: a rolled repeat polling inside a wait-while, then a wait-while
// inside a counting repeat — both countdowns at depth 0, shared
// sequentially through the while layers (§7.2, §7.3, §15).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_mixed1) { TEST_CORE_SV; }
// Jumps bind to the innermost loop across mixed nesting: break and
// continue leave a perpetual while inside a counting repeat, whose
// countdown keeps counting laps regardless (§7.2, §8).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_jump1) { TEST_CORE_SV; }
// A break abandoning an inner countdown inside a while, then the while's
// own continue: the abandoned lap's commit coalesces under the next
// entry's reload through the while layer (§6, §7.2, §8).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_jump2) { TEST_CORE_SV; }

// —— §6/§6.1: scope-local blocking temporaries ——

// The §6 example itself: a sized temporary in an unnamed block, read
// through a part-select — materialized as a module-level wire carrying
// the declared type, so the 9-bit sum truncates exactly as the source
// did and the select finds a name to apply to (§6.1, §11.6).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_temp0) { TEST_CORE_SV; }
// Repeated assignment collapses to the last value; a trivial value stays
// inline, a computed one earns the wire; substitution reaches into a
// verbatim branch that reads the temporary (§6.1).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_temp1) { TEST_CORE_SV; }
// The same temporary name in two segments computing the same expression:
// one shared wire — naming, not binding, and mutually exclusive states
// never contend (§6.1, §15).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_temp2) { TEST_CORE_SV; }
// A temporary declared, assigned and read entirely inside a
// cut-point-free branch: ordinary scoped SystemVerilog, kept verbatim in
// the action (§6, §6.1).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_temp3) { TEST_CORE_SV; }
// A temporary declared in a scope a cut point spans: it would have to
// outlive the cycle (§6, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_temp_err1) { TEST_ERROR_SV; }
// '<=' to a temporary that takes '=': one variable cannot be both a wire
// and a flop (§6.1 consequence 3, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_temp_err2) { TEST_ERROR_SV; }
// A temporary read before its first assignment in the segment (§6.1, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_temp_err3) { TEST_ERROR_SV; }
// '=' under a branch to a temporary declared outside it: the value would
// be conditional, which v1 does not if-convert (§6.1, §9, §C.3).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_temp_err4) { TEST_ERROR_SV; }
// Shadowed and sibling same-named locals uniquify in ScopeResolution —
// substitution binds by name, and renaming beats refusing legal
// SystemVerilog (§6.1): a temporary under an enclosing temporary's name
// (alpha0), under a module declaration's (alpha1), under a rolled for's
// index (alpha2); a task's sibling cut-spanning statics keeping two
// storages (alpha3); a task local under a const-ref formal's name, the
// clock staying the clock (alpha4).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_alpha0) { TEST_CORE_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_alpha1) { TEST_CORE_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_alpha2) { TEST_CORE_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_alpha3) { TEST_CORE_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_alpha4) { TEST_CORE_SV; }
// A formal or a local of a task under the name of a signal that a task it
// calls reads, at any depth and in a default value (alpha5), also when the
// new name is the one of another formal (alpha6).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_alpha5) { TEST_CORE_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_alpha6) { TEST_CORE_SV; }
// A name declared twice in the body of a task, by an argument and a local or
// by two locals (IEEE 1800-2017 §23.9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_alpha_err2) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_alpha_err3) { TEST_ERROR_SV; }
// A statement that several states hold: each copy has its own locals and
// labels, the declarations lead, and an initial value is taken each time.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_copies0) { TEST_CORE_SV; }
// A type that reads the size of an argument or of a local (ADR-0030 §5): the
// register, the temporary and the wire in the module have the number, or the
// parameter that is kept.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_types0) { TEST_CORE_SV; }
// Another read of a local in a type has nothing to stand for it.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_types_err0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_types_err1) { TEST_ERROR_SV; }

// A real temporary or formal holds a constant, and what reads it is computed
// on reals (IEEE 1800-2017 §6.12.1).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_real0) { TEST_CORE_SV; }
// Such a constant is rounded by the integers it is assigned to: the formals
// of a nested task, one of them a count, and a temporary.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_real1) { TEST_CORE_SV; }
// A real formal given a call to a constant function holds the value the call
// returns.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_real2) { TEST_CORE_SV; }
// A value known at run time only: in a temporary, an input formal and an
// inout one.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_real_err0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_real_err1) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_real_err2) { TEST_ERROR_SV; }
// A real computed at run time given to an integral formal, or to a decoded
// output read later in its segment: a size cast would stand for the
// conversion, and it does not convert a real (IEEE 1800-2017 §6.24.1).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_real_err3) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_real_err4) { TEST_ERROR_SV; }
// A real output formal written with '<=' would be a real register.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_real_err5) { TEST_ERROR_SV; }

// The wrap-around temptation: a temporary declared in a loop body whose
// wait sits between the end-of-lap '=' and the next lap's read. The
// declaring scope spans the cut point, so the declaration itself is the
// error — scoping forbids the wrap before any flow analysis could (§6,
// §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_temp_err6) { TEST_ERROR_SV; }
// The subtler wrap: the declaration is legal — a cut-point-free block at
// the end of the lap — but the next lap's read sits outside it. The
// environment died with the block's frame, and the dangling read errors
// (§6, §6.1, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_temp_err7) { TEST_ERROR_SV; }
// A narrow temporary aliasing a wider signal: the wire carries the
// declared [3:0], so the truncation the declaration means survives —
// aliases materialize too, correctness before economy (§6.1, §11.6).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_temp4) { TEST_CORE_SV; }
// A signed temporary: the wire keeps the signing, so `>>>` and the
// negative compare read as the source meant them (§6.1).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_temp5) { TEST_CORE_SV; }
// A keyword-width temporary (`int`): the wire takes the keyword's 32
// signed bits, not a 1-bit default (§6.1).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_temp6) { TEST_CORE_SV; }
// Sibling scopes reusing one temporary name at different widths — and
// the same expression at different declared widths: two wires, each
// typed by its own declaration, never shared across types (§6.1, §11.6).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_temp7) { TEST_CORE_SV; }
// A declaration initializer is the first assignment: `logic [8:0] sum =
// a + b;` names the value like the two-statement form (§6).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_temp8) { TEST_CORE_SV; }
// A constant folds inline, truncated to the declared width at
// substitution time — the one value that never earns a wire (§6.1).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_temp9) { TEST_CORE_SV; }
// An unassigned temporary read in a fork condition: the pass's own
// diagnostic, not a downstream undeclared-identifier surprise (§6.1,
// §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_temp_err10) { TEST_ERROR_SV; }
// repeat (1) rolled with a jump inside: the single pass still owns its
// break/continue — break falls through past the pass, never out of an
// enclosing loop (IEEE 1800-2017 §12.7.2, ADR-0014 §8).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_repeat3) { TEST_CORE_SV; }
// A keyword-width count (`int n`): no packed dims, 32 bits all the same —
// the countdown takes the full declared width (§7.2).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_repeat4) { TEST_CORE_SV; }
// A constant repeat count that folds negative: the loop cannot execute a
// negative number of times, and tools disagree on what it means — almost
// always a parameterization off-by-N, rejected loudly (§7.2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_repeat_err1) { TEST_ERROR_SV; }
// Two sequential rolled fors sharing one module-level index: the first
// loop's exit step and the second's entry init land in one segment, and the
// induced commits coalesce blocking-style — last wins — instead of tripping
// §6 (§7.2, §7.3's one-declared-counter idiom).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_for1) { TEST_CORE_SV; }
// The rolled for's index resolves to an input port: the machine cannot
// drive it (§7.2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_for_err1) { TEST_ERROR_SV; }
// A non-constant repeat count that is not a plain signal: no declared
// width for the countdown to take (§7.2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_repeat_err2) { TEST_ERROR_SV; }
// A rolled for whose index is declared nowhere at module level (§7.2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_for_err2) { TEST_ERROR_SV; }
// The perpetual form (§2): a multi-cycle prologue above the loop, then
// forever on the §7.3 back-edge with no exit test — and no hold state,
// since no path ends the process.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_forever0) { TEST_CORE_SV; }
// forever escaped by break (§8): the jump is the only way past the loop,
// and the path it opens ends the process — the hold state returns.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_forever1) { TEST_CORE_SV; }
// forever with no cut point: the §9 zero-delay row, on the perpetual form.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_forever_err0) { TEST_ERROR_SV; }
// The A.1 WAIT_SEND idiom with a compound condition: the empty leg that
// takes `if (!(go && rdy))` yet skips its identical while carries the
// contradiction through a negated conjunction — flattened parts against
// the whole — and prunes like the single-identifier form (§C.4).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_prune0) { TEST_CORE_SV; }
// Two rolled repeats over the same count in one zero-time segment: the
// walk's own complement pair — `n == 0` from the first skip, `n != 0` from
// the second entry — names an empty path, pruned rather than emitted as a
// dead arm (§C.4).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_prune1) { TEST_CORE_SV; }
// An impure system call in a fork condition: the walk assumes a condition
// reads stably within its zero-time segment — pruning and guard reuse are
// both wrong otherwise — so it is rejected, not silently mis-pruned
// (ADR-0014 §9, §C.4).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_prune_err0) { TEST_ERROR_SV; }
// while (1'b1) is the perpetual form spelled differently: the constant
// test folds at the loop head, no dead exit leg, no hold state beyond the
// one break opens — the same machine forever produces (§2, §7.3).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_forever2) { TEST_CORE_SV; }

// —— The §9 table, row by row (§12 phase 7) ——

// Cut points over different signals: multi-clock scheduling is out of
// scope, and picking one would mis-compile (§2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_clock_err0) { TEST_ERROR_SV; }
// A level sensitivity `@(sig)`: no clock at all (§2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_clock_err1) { TEST_ERROR_SV; }
// '#' delay: simulation timing with no hardware meaning (§9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_delay_err0) { TEST_ERROR_SV; }
// A system task: no hardware meaning — the mark landed on testbench
// code? (§9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_systask_err0) { TEST_ERROR_SV; }
// A level-sensitive wait: not an edge, no boundary to cut at (§9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_wait_err0) { TEST_ERROR_SV; }
// A free blocking assignment: '=' names a combinational value the
// lowering does not handle yet (§6, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_blocking_err0) { TEST_ERROR_SV; }
// A marked always whose body holds a wait: not compiled — the message
// carries the one-line initial-forever rewrite (§9, §15.1).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_always_err0) { TEST_ERROR_SV; }
// The mark on an item that is not a process (§2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_mark_err0) { TEST_ERROR_SV; }
// The mark on an initial with no wait: nothing to compile (§2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_mark_err1) { TEST_ERROR_SV; }
// The level is high unless it is given, whatever the name of the reset (§5).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_reset0) { TEST_CORE_SV; }
// A reset made inside the module, active low (§5).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_reset1) { TEST_CORE_SV; }
// No reset is given, and none is taken from the names of the inputs (§5, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_reset_err0) { TEST_ERROR_SV; }
// The reset names nothing in the module, or a parameter (§5, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_reset_err1) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_reset_err2) { TEST_ERROR_SV; }
// A member of an interface port, as a string, as an identifier, and in an
// array of ports (§5, §6.3).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_reset_iface0) { TEST_CORE_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_reset_iface1) { TEST_CORE_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_reset_iface2) { TEST_CORE_SV; }
// A path that is not a member of an interface port of the module (§5, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_reset_iface_err0) { TEST_ERROR_SV; }
// An unknown veriparse_ attribute is ignored with a warning (§3).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_attr1) { TEST_CORE_SV; }
// An attribute of another tool is left alone (§3).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_attr0) { TEST_CORE_SV; }
// fork/join: concurrent control flow the state model cannot express (§9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_fork_err0) { TEST_ERROR_SV; }
// disable: abortive control flow the state model cannot express (§9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_disable_err0) { TEST_ERROR_SV; }
// §7.4's task matrix: the inliner makes each golden the machine its
// file spells — reuse and naming (task0), captures with the shared
// countdown (task1), the post-inline unroll re-run (task2), task-in-
// task composition (task3), temporaries and decoded outputs from task
// text (task4), the automatic per-site hoist (task5), the NBA inout
// with copy-out at return (task6), a cut-point-free body folding into
// its caller (task7), and the static shared hoist (task9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task0) { TEST_CORE_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task1) { TEST_CORE_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task2) { TEST_CORE_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task3) { TEST_CORE_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task4) { TEST_CORE_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task6) { TEST_CORE_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task7) { TEST_CORE_SV; }
// A ref formal is pure substitution — measured aliasing: the decoded
// strobe is driven through the ref with per-lap re-assertion (§7.4).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task8) { TEST_CORE_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task9) { TEST_CORE_SV; }
// A const ref task formal: the same substitution as ref, plus the
// write refusal §13.5.2 makes it (§7.4).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task10) { TEST_CORE_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err13) { TEST_ERROR_SV; }
// The clock and enable arriving through const ref aliases: the task's
// @(posedge ck iff ce) substitutes to the process's clk/en, and §2's
// uniformity plus §5.3's single-enable rule judge the result — the
// golden gets the if(en) gate, the twins get the mixed-clock and
// mixed-enable refusals through the alias (§2, §5.3, §7.4).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task11) { TEST_CORE_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err14) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err15) { TEST_ERROR_SV; }
// A wait reading a copied-in formal: the §13.3 copy never toggles
// again, so the source would hang on it — const ref is the spelling
// (§7.4, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err16) { TEST_ERROR_SV; }
// A net actual on a reference formal: "Nets and selects into nets shall
// not be passed by reference" — an input logic port is a net (§23.2.2.3),
// the conforming clock port is 'input var logic clk'; an output with an
// implicit data type is the net kind too, where the explicit 'output
// logic' form is a variable (§7.4, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err19) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err20) { TEST_ERROR_SV; }
// Default argument values (IEEE §13.5.3, measured): an omitted trailing
// actual takes the formal's default, evaluated in the declaring scope —
// which inlining preserves; a package default resolves against package
// symbols before the splice. No default and no actual is the error
// (§7.4, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_dflt0) { TEST_CORE_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_dflt1) { TEST_CORE_PKG_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_dflt_err0) { TEST_ERROR_SV; }
// A task return jumps to the body's end and the copy-out still runs
// (IEEE §13.3, measured): the lowering restructures every return path to
// fall out of the block — early-exit branch, both-branch return with its
// unreachable tail dropped, a return escaping an unnamed block. A return
// conditional within its branch, inside a loop, or carrying a value is
// refused (§7.4, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_ret0) { TEST_CORE_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_ret1) { TEST_CORE_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_ret_err0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_ret_err1) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_ret_err2) { TEST_ERROR_SV; }
// The review round's regressions, test-first. A call inside an unrolled
// loop: each clone is its own call site with its own copy-in — the
// unroll runs before inlining for user loops, and cloned induced
// commits re-adopt after the post-substitution re-run (§7.4).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_loop0) { TEST_CORE_SV; }
// An actual constant once the loop is unrolled leaves no capture register,
// and every actual reads at its formal's width (§7.4, IEEE §13.5).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_arg0) { TEST_CORE_SV; }
// An interface member or a formal of the calling task named like a wider
// module port is not read at that port's type; an inout converts both ways.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_arg1) { TEST_CORE_SV; }

// A constant passed through an input formal of the calling task is a
// constant at the inner call: no capture register at any depth (§7.4).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_arg2) { TEST_CORE_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_loop1) { TEST_CORE_SV; }
// The marker identity survives cloning even for a '<='-written formal:
// the clone's capture keeps its pragma where the body write has none,
// so the shape the pointer re-adoption had to refuse is simply
// supported (§7.4).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_loop2) { TEST_CORE_SV; }
// (* veriparse_no_unroll *) on a while: pointless but legal, and the
// loops inside its body still lower (§7.2).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_repeat10) { TEST_CORE_SV; }
// A capture inside a cut-point-free branch still forward-substitutes:
// the branch's reader sees the actual, per §13.3 blocking copy-in.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_br0) { TEST_CORE_SV; }
// A signal has the name the register of a static local would take: the
// register takes the next free one (§7.4, ADR-0030 §3).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_names0) { TEST_CORE_SV; }
// A path into a task the machine took in has nothing left to read.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err21) { TEST_ERROR_SV; }
// The values that a static variable or a static task keeps from one entry to
// the next (§7.4, IEEE 1800-2017 §6.21, §13.3.1).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_static0) { TEST_CORE_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_static_err0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_static_err1) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_static_err2) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_static_err3) { TEST_ERROR_SV; }
// The resolution of the scopes separates the task local from the const-ref formal
// it shadowed; the residue is this testcase's genuine §6 double commit
// (the clean shape is the fsm_alpha4 golden).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err22) { TEST_ERROR_SV; }
// A nested call copying out into the caller's formal: the induced
// commit carries §13.3's immediate visibility to same-segment readers.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_nest0) { TEST_CORE_SV; }
// A nested copy-out into the caller's formal makes the formal storage
// even when the actual is a constant — never a substituted literal
// lvalue (§7.4, §13.3).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_nest1) { TEST_CORE_SV; }
// A nested task's copy-out writing through the caller's const ref is
// the §13.5.2 write refusal, arriving indirectly.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err26) { TEST_ERROR_SV; }
// A cut-spanning array local: an array register is not hoisted yet —
// refused, never silently truncated to a scalar (§7.4, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err27) { TEST_ERROR_SV; }
// A cut-spanning static local with an initializer: a static local
// initializes once, which the machine's reset re-runs — refused, never
// silently dropped (§6.21, §7.4, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err28) { TEST_ERROR_SV; }
// An output formal assigned on only some paths: the copy-out reads it
// on every path, so the assign-before-read check demands the all-paths
// write (§7.4, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err29) { TEST_ERROR_SV; }
// The assign-before-read check sees reads everywhere — an if condition
// is a read as much as an rvalue is (§7.4).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err24) { TEST_ERROR_SV; }
// A constant actual on a '<='-written input formal takes the capture
// register like any written formal — never a constant lvalue (§7.4).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task12) { TEST_CORE_SV; }
// A hierarchical reference whose leaf matches a formal stays itself:
// substitution binds simple names only (§7.4).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_hier0) { TEST_CORE_SV; }
// A select into a net passed by ref is the same §13.5.2 refusal as the
// whole net.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_funcref_err2) { TEST_ERROR_SV; }
// A statement call naming no known task (§9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err25) { TEST_ERROR_SV; }
// Reference formals on functions: a const ref reads its actual live and
// stays pure; a write through any ref is the side effect the model
// would miss; ref needs function automatic (§7.4, §9, IEEE §13.5.2).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_funcref0) { TEST_CORE_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_funcref_err0) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_funcref_err1) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err1) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err2) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err3) { TEST_ERROR_SV; }
// A path read in a task into one of its own blocks is refused: the copy in
// the machine would read the storage of the task.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err30) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err4) { TEST_ERROR_SV; }
// '<=' through a ref: no nonblocking assignment to an automatic —
// measured, vsim and iverilog both enforce it (§7.4, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err5) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err6) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err7) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err8) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err9) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err10) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err11) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err12) { TEST_ERROR_SV; }
// No nonblocking assignment to automatic storage (IEEE §6.21, measured —
// vsim enforces it): an automatic task's cut-spanning local and its
// '<='-committed inout formal are both refused (§7.4, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err17) { TEST_ERROR_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_task_err18) { TEST_ERROR_SV; }
// Tasks declared in a package, reached by import or by pkg:: scope: the
// package cannot see module scope (IEEE §26.2), so its only channel to the
// machine is its formals — PackageInliner splices the task into the module
// and the inliner takes over unchanged (§7.4). The legal shapes: a static
// task commits through output/inout and cannot wait; an automatic task
// waits through a const ref clock and drives decoded outputs by ref.
// An interface port is kept as it stands: its members are signals of the
// machine, reachable by their whole path, and no pass inlines the interface
// away (ADR-0014 §6, IEEE 1800-2017 §25.3).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_iface0) { TEST_CORE_SV; }
// Interface members as task actuals: copy-in of one, copy-out to another.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_iface1) { TEST_CORE_SV; }
// A ref formal aliasing an interface member, beside a temporary carrying the
// member's leaf name: the two never alias.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_iface2) { TEST_CORE_SV; }
// '=' to an interface member: a member takes '<=' like any other register.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_iface_err0) { TEST_ERROR_SV; }
// '<=' through a path that is not an interface port of this module.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_iface_err1) { TEST_ERROR_SV; }
// A ref actual reaching into another scope, not an interface member.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_iface_err2) { TEST_ERROR_SV; }
// A copy-out under a cut-point-free branch: the commit is emitted verbatim
// and must carry the member's whole path.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_iface3) { TEST_CORE_SV; }
// §13.3 copy-out visibility is immediate for a member too: the read after
// the call sees the value the call left.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_iface4) { TEST_CORE_SV; }
// Elements of an interface-port array are distinct signals when the index
// is constant.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_iface5) { TEST_CORE_SV; }
// A task called through the interface port, twice: HierCallResolution
// splices it first, the inlining stems BUS_PING_0/BUS_PING_1 name the
// per-site states, and the spliced waits clock on the port's own clock
// member (ADR-0015 §5.1).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_iface6) { TEST_CORE_IFACE_SV; }
// A decoded output reading a member this process does not drive: it can
// change on the arrival edge like the input it is.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_iface_err3) { TEST_ERROR_SV; }
// A hierarchical name indexed by a variable has no static identity.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_iface_err4) { TEST_ERROR_SV; }

TEST(PassesTransformation_ImplicitFsmElaboration, fsm_pkg0) { TEST_CORE_PKG_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_pkg1) { TEST_CORE_PKG_SV; }
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_pkg2) { TEST_CORE_PKG_SV; }
// A second clock domain beside the marked process: the mark is
// per-process, the clk2 always_ff passes through verbatim (§2).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_clk2_0) { TEST_CORE_SV; }
// A system function outside the constant/query subset in expression
// position (§9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_sysfunc_err0) { TEST_ERROR_SV; }
// A function that writes non-local state, called in the process:
// expression position is no place for a side effect (§9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_func_err0) { TEST_ERROR_SV; }
// A pure function passes through as the ordinary combinational call it
// is (§9): the accepted half of the same row.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_func0) { TEST_CORE_SV; }
// A target the marked process shares with another process: the output
// would not conform to IEEE §9.2.2.4, which is the stronger reason to
// refuse (§9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_multidrive_err0) { TEST_ERROR_SV; }
// Mixed posedge/negedge over one signal: one clock, one edge, per
// process (§2, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_clock_err2) { TEST_ERROR_SV; }
// The §20.9 bit-vector functions are as synthesizable and stable as the
// §20.5-§20.8 queries: $countones passes through (§9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_sysfunc0) { TEST_CORE_SV; }
// $random in a cut-point-free condition: no fork to poison, but the call
// would land verbatim in the always_ff — rejected wherever it appears
// (§9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_sysfunc_err1) { TEST_ERROR_SV; }
// $random in an `iff` wait condition: the enable is read at every state's
// entry, the least stable place of all (§5.3, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_sysfunc_err2) { TEST_ERROR_SV; }
// The impurity hides inside the called function's body: the purity check
// scans what the function calls, not only what it assigns (§9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_func_err1) { TEST_ERROR_SV; }
// A static-lifetime function writing a local: the local carries state
// across calls — successive evaluations differ, which breaks the walk's
// stable-read assumption; `automatic` is the one-word fix (§9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_func_err2) { TEST_ERROR_SV; }
// The other writer hides behind a task call: the task's body drives the
// register, the calling process makes it a driver (IEEE §9.2.2.4, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_multidrive_err1) { TEST_ERROR_SV; }
// The other writer sits inside a generate block (IEEE §9.2.2.4, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_multidrive_err2) { TEST_ERROR_SV; }
// A block-local variable shadowing the FSM's register name in another
// process: scope-blind name matching must not refuse the legal design
// (IEEE §9.2.2.4, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_multidrive0) { TEST_CORE_SV; }
// Another process writes through an indexed part-select whose index is
// the FSM's register: the index is a read, not a drive (IEEE §9.2.2.4,
// §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_multidrive1) { TEST_CORE_SV; }
// §10.1 label naming, every shape at once: an action label names its
// state (IDLE), a label over two cut points takes ordinals (COUNT_0/1),
// nested labels compose outward-in (BIT_LOW, BIT_HIGH), an unlabelled
// segment keeps the global ordinal, and a label on the init segment warns
// and is dropped — the reset branch is not a state.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_name0) { TEST_CORE_SV; }
// A label that resolves to the same generated name as an ordinal state:
// collisions error, never silently rename (§10, §10.1).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_name_err0) { TEST_ERROR_SV; }
// veriparse_encoding = "one_hot": one bit per state, constants 1 << i
// (§3).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_hint0) { TEST_CORE_SV; }
// veriparse_encoding = "gray": i ^ (i >> 1) in clog2 bits (§3).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_hint1) { TEST_CORE_SV; }
// The reset hints together: a named reset with an overridden active
// level, the async flavour adding the reset's own edge to the
// sensitivity, and a custom declaration prefix (§3, §5).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_hint2) { TEST_CORE_SV; }
// An encoding value the table does not define (§3, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_hint_err0) { TEST_ERROR_SV; }
// The other writer is an instance output port, visible through the parsed
// modules the driver supplies (IEEE §9.2.2.4, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_multidrive_err3) { TEST_ERROR_MAP_SV; }
// The child declares its ports non-ANSI style: the direction lives in a
// body declaration, not the header, and the check resolves it there
// (IEEE §9.2.2.4, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_multidrive_err4) { TEST_ERROR_MAP_SV; }
// A label spelling the state register's own generated name: the ordinal
// scheme excluded that by construction, labels must be checked for it
// (§10, §10.1).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_name_err1) { TEST_ERROR_SV; }
// A labelled cut-point-free block on one arm of a fork does not delimit
// the state alone: the name is dropped with a warning and the state keeps
// its ordinal, while the arm that holds a cut point names its own state
// through the stack (§10.1).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_name1) { TEST_CORE_SV; }
// A label containing the first cut point, met on the entry walk: it names
// that state — no init-segment warning, which is only for a label whose
// block holds no cut point at all (§5.1, §10.1).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_name2) { TEST_CORE_SV; }
// A veriparse_prefix hint colliding with another marked process's prefix
// — hint or ordinal: rejected where the prefix is assigned, naming the
// clash (§3, §10).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_hint_err1) { TEST_ERROR_SV; }
// A field captured a byte at a time through part selects, with no reset
// value: the selects together assign the register (§6.4).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_partsel0) { TEST_CORE_SV; }
// The forms of a select target: disjoint part selects in one segment, a
// whole commit against a bit across the arms of a branch, variable
// indexes, an array element, and a read of the bits a select assigned
// (§6.4).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_partsel1) { TEST_CORE_SV; }
// Two selects sharing a bit in one segment (§6.4, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_partsel_err0) { TEST_ERROR_SV; }
// A whole commit and a select in one segment (§6.4, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_partsel_err1) { TEST_ERROR_SV; }
// A variable-index select beside another commit to its register (§6.4,
// §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_partsel_err2) { TEST_ERROR_SV; }
// Bits read before any path assigns them, the others assigned by a
// select (§6.4, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_partsel_err3) { TEST_ERROR_SV; }
// A concatenation as a nonblocking target (§6.4, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_partsel_err4) { TEST_ERROR_SV; }
// A select of a task's output formal (§6.4, §7.4, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_partsel_err5) { TEST_ERROR_SV; }
// A register assigned whole on one path and by covering selects on
// another, meeting at a state and across the arms of a branch (§6.4).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_partsel2) { TEST_CORE_SV; }
// An `iff` enable reading one bit the init segment assigns by a select
// (§5.3, §6.4).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_partsel3) { TEST_CORE_SV; }
// The index of a select target substituted under an attribute and in a
// task called under a branch (§6.1, §6.4).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_partsel4) { TEST_CORE_SV; }
// A member of an interface port array read before it is assigned (§6.3,
// §6.4, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_partsel_err6) { TEST_ERROR_IFACE_SV; }
// A whole commit beside a variable-index select of a member of an
// interface port array (§6.3, §6.4, §9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_partsel_err7) { TEST_ERROR_IFACE_SV; }
// A decoded output read in the segment that assigns it, from a value of
// another width or sign: the reader takes it at the output's declared type
// (§6.1, §6.2).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_decode_read0) { TEST_CORE_SV; }

// An assignment pattern as that value: the readers take a wire of the
// output's type (IEEE 1800-2017 §10.9).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_decode_read1) { TEST_CORE_SV; }

// The waits after a forever nothing breaks out of give no state (§10.4).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_unreachable0) { TEST_CORE_SV; }

// The leading wait of a handshake and the wait of its while are one state
// (§10.4).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_merge0) { TEST_CORE_MERGE_SV; }

// States differing in a decoded output, a commit or where they lead stay
// apart.
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_merge1) { TEST_CORE_MERGE_SV; }
// The state register under the attributes the user gives: one with a value,
// one without (§10).
TEST(PassesTransformation_ImplicitFsmElaboration, fsm_state_attr0)
{
    auto value = std::make_shared<AST::StringConst>();
    value->set_value("none");
    auto encoding = std::make_shared<AST::Pragma>();
    encoding->set_name("fsm_encoding");
    encoding->set_expression(AST::to_node(value));
    auto keep = std::make_shared<AST::Pragma>();
    keep->set_name("keep");
    Passes::Transformations::FsmOptions options;
    options.state_attributes = std::make_shared<AST::Pragma::List>();
    options.state_attributes->push_back(encoding);
    options.state_attributes->push_back(keep);
    TEST_CORE_SV_WITH(options);
}
