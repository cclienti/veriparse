// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_PASSES_TRANSFORMATIONS_FSM_MACHINE
#define VERIPARSE_PASSES_TRANSFORMATIONS_FSM_MACHINE

#include <veriparse/AST/nodes.hpp>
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

/**
 * @brief The state machine of one marked process (ADR-0014 §10.4): built
 * by the path walk of ImplicitFsmElaboration, read by its emission and by
 * the state map.
 *
 * The walk gives one state per cut point, in source order. A state keeps
 * the cut points it stands for, so its source lines stay known whatever
 * happens to the machine afterwards.
 */
struct FsmMachine
{
    /// One path of the path cover (§C.3): the guard it is taken under —
    /// over entry values, null meaning unconditional — the statements it
    /// executes, and the state it enters. Cut-point-free branches stay
    /// verbatim inside the action (§4), so the path count follows the
    /// reachable cut points, never the conditionals between them.
    struct Transition
    {
        AST::Node::Ptr guard;
        AST::Node::ListPtr action;
        std::size_t next = 0;
        /// §6.2: the decoded outputs' values at this path's end — the
        /// arrival values of the state it enters.
        std::map<std::string, AST::Node::Ptr> decode;
    };

    /// A decoded output in one state (§6.2): a (guard, value) chain. A
    /// single entry with a null guard is unconditional, else the last
    /// entry is the else.
    using DecodeArm = std::vector<std::pair<AST::Node::Ptr, AST::Node::Ptr>>;

    /// A wait of the process, its rank in source order, and the §10.1
    /// label composition in force there — empty when no label names it.
    struct CutPoint
    {
        std::size_t index = 0;
        AST::EventStatement::Ptr wait;
        std::string stem;
    };

    struct State
    {
        /// In enumeration order, first match wins. Only the hold state has
        /// none, and stays put — and, until the first transformation, a
        /// state no path reaches.
        std::vector<Transition> out;
        /// The cut points this state stands for, in source order. Empty
        /// for the hold state, which no wait opens.
        std::vector<CutPoint> cut_points;
        /// Output name to its arm. Empty when nothing arrives here.
        std::map<std::string, DecodeArm> decode;
        /// The state a one-shot parks in (§2).
        bool hold = false;
        std::string name;
        /// The encoded value, once the encoding is assigned.
        unsigned int value = 0;
    };

    /// §6.2 output encoding: the slice of the state register that is a
    /// decoded output.
    struct OutputSlice
    {
        std::string name;
        unsigned int lsb = 0;
        unsigned int width = 0;
    };

    std::vector<State> states;
    /// The state the reset branch enters, the statements it executes, and
    /// the decoded outputs' values there.
    std::size_t entry = 0;
    AST::Node::ListPtr init;
    std::map<std::string, AST::Node::Ptr> init_decode;

    /// Width of the state register, and its output slices under the
    /// output encoding: known once the encoding is assigned.
    unsigned int width = 0;
    std::vector<OutputSlice> output_slices;

    /// How many cut points the process has, and the ones of the removed
    /// states.
    std::size_t cut_point_count = 0;
    std::vector<CutPoint> removed;

    /// The primitives a transformation changes the states with. A state
    /// index names a position: removing a state renumbers the ones after
    /// it, so a step removing several goes from the last to the first.

    /// Every transition entering @p from, the reset branch included,
    /// enters @p to.
    void redirect(std::size_t from, std::size_t to);

    /// Fold state @p gone into @p kept: what entered it enters @p kept,
    /// which now stands for its cut points too.
    void merge(std::size_t kept, std::size_t gone);

    /// Remove a state nothing enters.
    void remove(std::size_t gone);

    /// Whether the reset branch leads to each state.
    std::vector<bool> reachable() const;

    /// What every transformation must leave true: every target exists,
    /// every state is reachable, only the hold state has no transition,
    /// all transitions of a state but the last are guarded, every state
    /// has an arm for every decoded output, and each of the process's
    /// cut points is in one place.
    /// @return the first violation, empty when there is none
    std::string check() const;
};

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse

#endif
