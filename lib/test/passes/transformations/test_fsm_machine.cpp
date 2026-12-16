// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <gtest/gtest.h>

#include <veriparse/passes/transformations/fsm_machine.hpp>
#include <veriparse/passes/transformations/fsm_transform.hpp>
#include <veriparse/logger/logger.hpp>

#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace Veriparse;
using Passes::Transformations::FsmMachine;
using Passes::Transformations::FsmMergeEquivalent;
using Passes::Transformations::FsmOptions;
using Passes::Transformations::FsmPipeline;
using Passes::Transformations::FsmTransform;
using Passes::Transformations::FsmUnreachable;
using Passes::Transformations::make_fsm_pipeline;
using Passes::Transformations::run_fsm_pipeline;

namespace
{

AST::Node::Ptr name_of(const std::string &name)
{
    auto id = std::make_shared<AST::Identifier>("test", 1);
    id->set_name(name);
    return AST::to_node(id);
}

/// A machine whose states go where @p targets says: every transition but
/// the last of a state is guarded by `g<rank>`, and a state with no target
/// is the hold state.
FsmMachine machine_of(const std::vector<std::vector<std::size_t>> &targets)
{
    FsmMachine machine;
    machine.init = std::make_shared<AST::Node::List>();
    for(std::size_t i = 0; i < targets.size(); ++i) {
        FsmMachine::State state;
        state.name = "s" + std::to_string(i);
        state.hold = targets[i].empty();
        if(!state.hold) {
            state.cut_points.push_back({machine.cut_point_count++, nullptr, ""});
        }
        for(std::size_t t = 0; t < targets[i].size(); ++t) {
            FsmMachine::Transition transition;
            transition.next = targets[i][t];
            transition.action = std::make_shared<AST::Node::List>();
            if(t + 1 < targets[i].size()) {
                transition.guard = name_of("g" + std::to_string(t));
            }
            state.out.push_back(transition);
        }
        machine.states.push_back(state);
    }
    return machine;
}

std::vector<std::string> names_of(const FsmMachine &machine)
{
    std::vector<std::string> names;
    for(const auto &state : machine.states) {
        names.push_back(state.name);
    }
    return names;
}

using Names = std::vector<std::string>;

} // namespace

TEST(PassesTransformation_FsmMachine, check_accepts)
{
    EXPECT_EQ("", machine_of({{1}, {0, 2}, {}}).check());
}

TEST(PassesTransformation_FsmMachine, check_rejects)
{
    EXPECT_EQ("state 's1' is unreachable", machine_of({{0}, {0}}).check());

    auto unguarded = machine_of({{1, 0}, {0}});
    unguarded.states[0].out[0].guard = nullptr;
    EXPECT_EQ("state 's0' has an unguarded transition before its last", unguarded.check());

    auto stuck = machine_of({{1}, {0}});
    stuck.states[1].out.clear();
    EXPECT_EQ("state 's1' has no transition", stuck.check());

    auto undecoded = machine_of({{0}});
    undecoded.init_decode["y"] = name_of("a");
    EXPECT_EQ("state 's0' has no value for decoded output 'y'", undecoded.check());

    auto shared = machine_of({{1}, {0}});
    shared.states[1].cut_points = shared.states[0].cut_points;
    EXPECT_EQ("a cut point is lost or stands in two states", shared.check());

    auto lost = machine_of({{1}, {0}});
    lost.cut_point_count = 3;
    EXPECT_EQ("a cut point is lost", lost.check());

    // Removing a state something still enters leaves a target to nothing.
    auto dangling = machine_of({{1}, {0}});
    dangling.remove(1);
    EXPECT_EQ("state 's0' has a transition into no state", dangling.check());
}

// Folding a state renumbers the ones after it, moves the reset branch when
// it entered that state, and keeps its cut points in source order.
TEST(PassesTransformation_FsmMachine, merge)
{
    auto machine = machine_of({{1}, {2}, {3}, {0, 1}});
    machine.entry = 2;
    machine.merge(0, 2);
    EXPECT_EQ((Names{"s0", "s1", "s3"}), names_of(machine));
    EXPECT_EQ(0U, machine.entry);
    EXPECT_EQ(1U, machine.states[0].out[0].next);
    EXPECT_EQ(0U, machine.states[1].out[0].next);
    EXPECT_EQ(1U, machine.states[2].out[1].next);

    machine = machine_of({{1}, {2}, {0}});
    machine.merge(0, 2);
    machine.merge(0, 1);
    ASSERT_EQ(1U, machine.states.size());
    ASSERT_EQ(3U, machine.states[0].cut_points.size());
    for(std::size_t i = 0; i < 3; ++i) {
        EXPECT_EQ(i, machine.states[0].cut_points[i].index);
    }
    EXPECT_EQ("", machine.check());
}

TEST(PassesTransformation_FsmMachine, unreachable)
{
    // s1 and s3 enter each other and nothing enters them.
    auto machine = machine_of({{2}, {3}, {0, 4}, {1}, {}});
    FsmUnreachable().run(machine);
    EXPECT_EQ((Names{"s0", "s2", "s4"}), names_of(machine));
    EXPECT_EQ(1U, machine.states[0].out[0].next);
    EXPECT_EQ(2U, machine.states[1].out[1].next);
    EXPECT_EQ(2U, machine.removed.size());
    EXPECT_EQ("", machine.check());
}

// The partition is the coarsest one: two rings doing the same fold into
// one though no state of them shares a target with its twin, and one
// commit that differs keeps both whole.
TEST(PassesTransformation_FsmMachine, merge_equivalent)
{
    // s0 forks into the rings s1-s2 and s3-s4.
    auto rings = machine_of({{1, 3}, {2}, {1}, {4}, {3}});
    for(const std::size_t odd : {1U, 3U}) {
        rings.states[odd].out[0].action->push_back(name_of("act"));
    }
    auto different = rings;
    FsmMergeEquivalent().run(rings);
    EXPECT_EQ((Names{"s0", "s1", "s2"}), names_of(rings));
    EXPECT_EQ(1U, rings.states[0].out[0].next);
    EXPECT_EQ(1U, rings.states[0].out[1].next);
    EXPECT_EQ(2U, rings.states[1].cut_points.size());
    EXPECT_EQ("", rings.check());

    // One commit more in s4, and s3 differs from s1 by its target alone.
    different.states[4].out[0].action = std::make_shared<AST::Node::List>();
    different.states[4].out[0].action->push_back(name_of("other"));
    FsmMergeEquivalent().run(different);
    EXPECT_EQ(5U, different.states.size());

    // Two forks alike but for the guard.
    auto guarded = machine_of({{1, 2}, {0, 3}, {0, 3}, {}});
    auto other_guard = guarded;
    FsmMergeEquivalent().run(guarded);
    EXPECT_EQ(3U, guarded.states.size());
    other_guard.states[2].out[0].guard = name_of("h");
    FsmMergeEquivalent().run(other_guard);
    EXPECT_EQ(4U, other_guard.states.size());

    // The same texts in the same order, shared out differently between
    // the two transitions: g0: a; b: c; and g0: a, b; c: nothing.
    auto shared_out = machine_of({{1, 2}, {0, 3}, {0, 3}, {}});
    auto &first = shared_out.states[1].out;
    auto &second = shared_out.states[2].out;
    first[0].action->push_back(name_of("a"));
    first[1].guard = name_of("b");
    first[1].action->push_back(name_of("c"));
    second[0].action->push_back(name_of("a"));
    second[0].action->push_back(name_of("b"));
    second[1].guard = name_of("c");
    FsmMergeEquivalent().run(shared_out);
    EXPECT_EQ(4U, shared_out.states.size());
}

// States doing different things are told apart without comparing their
// trees, which logs every difference: the log would grow with the square
// of the machine.
TEST(PassesTransformation_FsmMachine, merge_equivalent_stays_quiet)
{
    std::vector<std::vector<std::size_t>> ring;
    for(std::size_t i = 0; i < 50; ++i) {
        ring.push_back({(i + 1) % 50});
    }
    auto machine = machine_of(ring);
    for(std::size_t i = 0; i < 50; ++i) {
        machine.states[i].out[0].action->push_back(name_of("act" + std::to_string(i)));
    }
    auto log = std::make_shared<std::ostringstream>();
    Logger::remove_all_sinks();
    Logger::add_stream_sink(log);
    FsmMergeEquivalent().run(machine);
    Logger::remove_all_sinks();
    EXPECT_EQ(50U, machine.states.size());
    EXPECT_EQ("", log->str());
}

// A step that breaks the machine stops the pipeline: nothing is emitted
// from what it left.
TEST(PassesTransformation_FsmMachine, pipeline_refuses_a_broken_machine)
{
    class Broken : public FsmTransform
    {
    public:
        std::string name() const override { return "broken"; }
        void run(FsmMachine &machine) const override { machine.remove(1); }
    };
    auto machine = machine_of({{1}, {0}});
    FsmPipeline pipeline = make_fsm_pipeline(FsmOptions());
    EXPECT_EQ(0, run_fsm_pipeline(pipeline, machine, name_of("anchor")));
    pipeline.push_back(std::make_unique<Broken>());
    EXPECT_EQ(1, run_fsm_pipeline(pipeline, machine, name_of("anchor")));
}
