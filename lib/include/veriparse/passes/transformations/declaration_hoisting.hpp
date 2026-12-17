// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_PASSES_TRANSFORMATIONS_DECLARATION_HOISTING
#define VERIPARSE_PASSES_TRANSFORMATIONS_DECLARATION_HOISTING

#include <veriparse/passes/transformations/transformation_base.hpp>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

/**
 * @brief Put the declarations of a procedural block or of a subroutine before
 * its statements (IEEE 1800-2017 A.6.3, A.2.8; ADR-0030 §4).
 *
 * A pass that dissolves a block (a nested one, the body of a loop, a constant
 * branch) leaves its declarations where it stood. The names are unique by
 * then, so moving a declaration up hides nothing.
 *
 * An automatic variable takes its initial value each time the block is
 * entered, a static one once, before time 0 (§6.21): the value of the first
 * becomes an assignment left in place, that of the second goes with the
 * declaration. In a `(* veriparse_fsm *)` process, a variable that says
 * neither takes its value at each entry (ADR-0014 §6). The lowering asks for
 * an assignment also when nothing moves (`entry_values`): in the process it
 * writes, the same declaration is static.
 */
class DeclarationHoisting : public TransformationBase
{
public:
    explicit DeclarationHoisting(bool entry_values = false) : m_entry_values(entry_values) {}

private:
    /**
     * @return zero on success
     */
    int process(AST::Node::Ptr node, AST::Node::Ptr parent) override;

    void hoist(const AST::Node::ListPtr &items) const;
    void split_initial_values(const AST::Node::ListPtr &items) const;

    const bool m_entry_values;
    bool m_procedural = false;
    /// Whether a variable that does not say it is automatic here.
    bool m_automatic = false;
    /// Whether the statements are those of a `(* veriparse_fsm *)` process.
    bool m_marked = false;
};

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse

#endif
