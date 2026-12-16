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

    /// A wait of the process, and the §10.1 label composition in force
    /// there — empty when no label names it.
    struct CutPoint
    {
        AST::EventStatement::Ptr wait;
        std::string stem;
    };

    struct State
    {
        /// In enumeration order, first match wins. A state with none stays
        /// put: the hold state, or a state no path reaches.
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
};

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse

#endif
