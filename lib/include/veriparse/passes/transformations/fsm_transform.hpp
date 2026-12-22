// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_PASSES_TRANSFORMATIONS_FSM_TRANSFORM
#define VERIPARSE_PASSES_TRANSFORMATIONS_FSM_TRANSFORM

#include <veriparse/passes/transformations/fsm_machine.hpp>
#include <memory>
#include <string>
#include <vector>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

/// What the user chooses about the machines the FSM lowering emits.
struct FsmOptions
{
    /// Fold equivalent states into one (ADR-0014 §10.4).
    bool merge = false;
    /// The attributes every state register carries, null for none
    /// (ADR-0014 §10).
    AST::Pragma::ListPtr state_attributes = nullptr;
};

/**
 * @brief A step from a machine to a machine (ADR-0014 §10.4), run between
 * the decode analysis and the encoding.
 *
 * A step changes the states through the primitives of FsmMachine, which
 * keep targets and provenance consistent, and leaves a machine that
 * FsmMachine::check() accepts. It must preserve what the machine lets be
 * observed: the commits of the registers and the decoded outputs, cycle by
 * cycle.
 */
class FsmTransform
{
public:
    virtual ~FsmTransform() = default;
    virtual std::string name() const = 0;
    virtual void run(FsmMachine &machine) const = 0;
};

/// Remove the states no run enters: a wait after a `forever` nothing
/// breaks out of.
class FsmUnreachable : public FsmTransform
{
public:
    std::string name() const override { return "unreachable"; }
    void run(FsmMachine &machine) const override;
};

/**
 * @brief Fold equivalent states into the first of them in source order.
 *
 * Two states are equivalent when every decoded output has the same arm in
 * both, and their transitions agree position by position on the guard, the
 * actions and the class of the target. The partition is the coarsest such
 * one. All are compared as emitted, so two states written
 * differently stay apart: that costs a state, never correctness.
 */
class FsmMergeEquivalent : public FsmTransform
{
public:
    std::string name() const override { return "merge-equivalent"; }
    void run(FsmMachine &machine) const override;
};

using FsmPipeline = std::vector<std::unique_ptr<FsmTransform>>;

/// The steps in the order they run. `unreachable` always comes first: the
/// machine's invariants hold from there on.
FsmPipeline make_fsm_pipeline(const FsmOptions &options);

/// Run the steps, checking the machine after each. A step that breaks an
/// invariant is an internal error, reported by name at @p anchor.
/// @return zero on success
int run_fsm_pipeline(const FsmPipeline &pipeline, FsmMachine &machine,
                     const AST::Node::Ptr &anchor);

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse

#endif
