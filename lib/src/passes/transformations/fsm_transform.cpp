// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/fsm_transform.hpp>
#include <veriparse/generators/verilog_generator.hpp>
#include <veriparse/logger/logger.hpp>
#include <cstddef>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

namespace
{

/// What a state shows and does, wherever it goes: its outputs, guards and
/// actions as the text they are emitted as, so that two states reading the
/// same are the same code. The counts tell where each list ends.
std::vector<std::string> behaviour_of(const FsmMachine::State &state)
{
    Generators::VerilogGenerator renderer;
    const auto text_of = [&renderer](const AST::Node::Ptr &node) {
        return node ? renderer.render(node) : std::string();
    };
    std::vector<std::string> text{state.hold ? "hold" : "", std::to_string(state.decode.size())};
    for(const auto &output : state.decode) {
        text.push_back(output.first);
        text.push_back(std::to_string(output.second.size()));
        for(const auto &leg : output.second) {
            text.push_back(text_of(leg.first));
            text.push_back(text_of(leg.second));
        }
    }
    for(const auto &transition : state.out) {
        text.push_back(text_of(transition.guard));
        text.push_back(std::to_string(transition.action ? transition.action->size() : 0));
        if(transition.action) {
            for(const auto &stmt : *transition.action) {
                text.push_back(text_of(stmt));
            }
        }
    }
    return text;
}

} // namespace

void FsmUnreachable::run(FsmMachine &machine) const
{
    const std::vector<bool> reached = machine.reachable();
    // From the last: removing a state renumbers the ones after it.
    for(std::size_t i = machine.states.size(); i-- > 0;) {
        if(!reached[i]) {
            machine.remove(i);
        }
    }
}

void FsmMergeEquivalent::run(FsmMachine &machine) const
{
    const auto &states = machine.states;
    const std::size_t count = states.size();

    // Partition refinement: states doing the same things start in one
    // class, which splits as long as two members go to different classes.
    // A class is named by its first state, so a partition is one vector.
    std::vector<std::size_t> first_of(count);
    std::map<std::vector<std::string>, std::size_t> behaviours;
    for(std::size_t i = 0; i < count; ++i) {
        first_of[i] = behaviours.emplace(behaviour_of(states[i]), i).first->second;
    }
    for(bool split = true; split;) {
        std::map<std::vector<std::size_t>, std::size_t> classes;
        std::vector<std::size_t> refined(count);
        for(std::size_t i = 0; i < count; ++i) {
            std::vector<std::size_t> key{first_of[i]};
            for(const auto &transition : states[i].out) {
                key.push_back(first_of[transition.next]);
            }
            refined[i] = classes.emplace(std::move(key), i).first->second;
        }
        split = refined != first_of;
        first_of = std::move(refined);
    }

    // From the last: folding a state renumbers the ones after it only.
    for(std::size_t i = count; i-- > 0;) {
        if(first_of[i] != i) {
            machine.merge(first_of[i], i);
        }
    }
}

FsmPipeline make_fsm_pipeline(const FsmOptions &options)
{
    FsmPipeline pipeline;
    pipeline.push_back(std::make_unique<FsmUnreachable>());
    if(options.merge) {
        pipeline.push_back(std::make_unique<FsmMergeEquivalent>());
    }
    return pipeline;
}

int run_fsm_pipeline(const FsmPipeline &pipeline, FsmMachine &machine, const AST::Node::Ptr &anchor)
{
    for(const auto &step : pipeline) {
        step->run(machine);
        const std::string problem = machine.check();
        if(!problem.empty()) {
            LOG_ERROR_N(anchor) << "the FSM transformation '" << step->name()
                                << "' broke the machine: " << problem
                                << " — please report this input";
            return 1;
        }
    }
    return 0;
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
