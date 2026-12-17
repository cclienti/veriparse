// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_PASSES_TRANSFORMATIONS_SCOPE_RESOLUTION
#define VERIPARSE_PASSES_TRANSFORMATIONS_SCOPE_RESOLUTION

#include <veriparse/passes/transformations/transformation_base.hpp>

#include <map>
#include <string>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

/**
 * @brief Give the declarations of the inner scopes of a module names that
 * nothing else in the module has (ADR-0030 §2).
 *
 * The blocks, the subroutines, the `for` headers and the generate blocks
 * are scopes of their own (IEEE 1800-2017 §23.9) and may declare the same
 * name. The passes that follow replace names in the whole module and move
 * statements out of their scope: they are right only when a name stands
 * for one declaration.
 *
 * Every simple name is bound by the rule of §23.9, and a hierarchical one
 * by the blocks on its path (§23.6). The names of the module itself never
 * change. An inner declaration whose name is taken becomes `t_0`, `t_1`, …
 * and its references follow. The indices of two loops that are not inside
 * one another may share a name: an index is never read outside its loop.
 */
class ScopeResolution : public TransformationBase
{
public:
    /// The new names by name as written, under the label of the block or of
    /// the subroutine that declares them. The new name is empty when two
    /// scopes of that label disagree.
    using Renamed = std::map<std::string, std::map<std::string, std::string>>;

    const Renamed &renamed() const { return m_renamed; }

private:
    /**
     * @return zero on success
     */
    int process(AST::Node::Ptr node, AST::Node::Ptr parent) override;

    Renamed m_renamed;
};

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse

#endif
