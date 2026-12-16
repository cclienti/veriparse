// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/fsm_machine.hpp>
#include <algorithm>
#include <iterator>
#include <limits>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

namespace
{

/// A target that names no state: what is left of a transition into a
/// removed state, for check() to find.
constexpr std::size_t k_no_state = std::numeric_limits<std::size_t>::max();

} // namespace

void FsmMachine::redirect(std::size_t from, std::size_t to)
{
    for(auto &state : states) {
        for(auto &transition : state.out) {
            if(transition.next == from) {
                transition.next = to;
            }
        }
    }
    if(entry == from) {
        entry = to;
    }
}

void FsmMachine::merge(std::size_t kept, std::size_t gone)
{
    auto &cuts = states[kept].cut_points;
    cuts.insert(cuts.end(), states[gone].cut_points.begin(), states[gone].cut_points.end());
    std::sort(cuts.begin(), cuts.end(),
              [](const CutPoint &a, const CutPoint &b) { return a.index < b.index; });
    states[gone].cut_points.clear();
    redirect(gone, kept);
    remove(gone);
}

void FsmMachine::remove(std::size_t gone)
{
    const auto &cuts = states[gone].cut_points;
    removed.insert(removed.end(), cuts.begin(), cuts.end());
    states.erase(std::next(states.begin(), static_cast<std::ptrdiff_t>(gone)));
    const auto renumber = [gone](std::size_t &index) {
        if(index == gone) {
            index = k_no_state;
        } else if(index > gone && index != k_no_state) {
            --index;
        }
    };
    for(auto &state : states) {
        for(auto &transition : state.out) {
            renumber(transition.next);
        }
    }
    renumber(entry);
}

std::vector<bool> FsmMachine::reachable() const
{
    std::vector<bool> reached(states.size(), false);
    std::vector<std::size_t> todo{entry};
    while(!todo.empty()) {
        const std::size_t index = todo.back();
        todo.pop_back();
        if(index >= states.size() || reached[index]) {
            continue;
        }
        reached[index] = true;
        for(const auto &transition : states[index].out) {
            todo.push_back(transition.next);
        }
    }
    return reached;
}

std::string FsmMachine::check() const
{
    if(entry >= states.size()) {
        return "the reset branch enters no state";
    }
    const std::vector<bool> reached = reachable();
    std::vector<std::size_t> cuts;
    for(const auto &cut : removed) {
        cuts.push_back(cut.index);
    }
    for(std::size_t i = 0; i < states.size(); ++i) {
        const auto &state = states[i];
        const std::string who = "state '" + state.name + "' ";
        if(!reached[i]) {
            return who + "is unreachable";
        }
        if(state.out.empty() != state.hold) {
            return who +
                   (state.hold ? "is the hold state and has a transition" : "has no transition");
        }
        for(std::size_t t = 0; t < state.out.size(); ++t) {
            if(state.out[t].next >= states.size()) {
                return who + "has a transition into no state";
            }
            if(!state.out[t].guard && t + 1 < state.out.size()) {
                return who + "has an unguarded transition before its last";
            }
        }
        for(const auto &output : init_decode) {
            const auto &arm = state.decode.find(output.first);
            if(arm == state.decode.end() || arm->second.empty()) {
                return who + "has no value for decoded output '" + output.first + "'";
            }
        }
        if(state.cut_points.empty() != state.hold) {
            return who + (state.hold ? "is the hold state and has a cut point"
                                     : "stands for no cut point");
        }
        for(const auto &cut : state.cut_points) {
            cuts.push_back(cut.index);
        }
    }
    // The ranks run from zero with no hole: sorted, each is its position.
    std::sort(cuts.begin(), cuts.end());
    for(std::size_t rank = 0; rank < cuts.size(); ++rank) {
        if(cuts[rank] != rank) {
            return "a cut point is lost or stands in two states";
        }
    }
    if(cuts.size() != cut_point_count) {
        return "a cut point is lost";
    }
    return "";
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
