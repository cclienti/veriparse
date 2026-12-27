// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_PASSES_TRANSFORMATIONS_FSM_ASSERTION_LOWERING
#define VERIPARSE_PASSES_TRANSFORMATIONS_FSM_ASSERTION_LOWERING

#include <veriparse/passes/transformations/transformation_base.hpp>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

/**
 * @brief Make an `if` of the immediate assertions whose action takes part in
 * the control flow of a marked process (ADR-0014 §6.5).
 *
 * `assert (c) P else F` runs P or F as `if (c) P else F` does (IEEE
 * 1800-2017 §16.3). When an action holds a wait, a jump, a loop, a `=` or a
 * task call, the lowering has to follow it, and the `if` is what the passes
 * after this one know. A missing `else` becomes the `$error` that a failing
 * assertion reports; a `cover` stays beside its `if`. The other assertions
 * are left as they are.
 *
 * The pass visits the marked processes and the tasks that only they call: a
 * task that the rest of the module calls too stays in the output.
 */
class FsmAssertionLowering : public TransformationBase
{
private:
    /**
     * @return zero on success
     */
    int process(AST::Node::Ptr node, AST::Node::Ptr parent) override;

    void lower(const AST::Node::Ptr &node);
};

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse

#endif
