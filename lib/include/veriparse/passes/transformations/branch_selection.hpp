// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_PASSES_TRANSFORMATIONS_BRANCH_SELECTION
#define VERIPARSE_PASSES_TRANSFORMATIONS_BRANCH_SELECTION

#include <veriparse/passes/transformations/transformation_base.hpp>
#include <veriparse/passes/analysis/module.hpp>
#include <veriparse/passes/analysis/unique_declaration.hpp>
#include <veriparse/AST/nodes.hpp>

#include <map>
#include <set>
#include <string>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

class BranchSelection : public TransformationBase
{
public:
    using FunctionMap = Analysis::Module::FunctionMap;

    BranchSelection() = default;

    BranchSelection(const FunctionMap &function_map);

    /**
     * @return zero on success.
     */
    virtual int run(AST::Node::Ptr node) override;

    /// Block name → the name each declaration of the block was given.
    using Dissolved = std::map<std::string, std::map<std::string, std::string>>;

    /**
     * @return the named generate blocks the last run dissolved, each with
     * the new name of the declarations it held. A block name dissolved more
     * than once is left out and listed by ambiguous().
     */
    Dissolved dissolved() const;

    /**
     * @return the block names the last run dissolved more than once
     */
    const std::set<std::string> &ambiguous() const { return m_ambiguous; }

private:
    /**
     * @return zero on success.
     */
    virtual int process(AST::Node::Ptr node, AST::Node::Ptr parent) override;

    /**
     * A generate conditional's selected block is dissolved into the
     * enclosing scope: its own declarations are renamed after it first
     * ("blk__x"; an unnamed block takes "genblk<n>", the IEEE 1800-2017
     * §27.6 name form, <n> counting the unnamed blocks dissolved in the
     * module), so they cannot clash with a name of that scope, and so are
     * the references that bind to them. A procedural conditional's block is
     * spliced as it is.
     */
    void localize_declarations(const AST::Node::Ptr &branch);

private:
    FunctionMap m_function_map;
    Analysis::UniqueDeclaration::IdentifierSet m_declared;
    unsigned m_unnamed_blocks = 0;
    // Nesting depth of processes and subroutines being walked.
    int m_procedural_depth = 0;
    // A conditional already resolved may be reached again once its parent
    // is walked anew; its block is renamed once. Owning the blocks keeps a
    // freed block's address from being taken for one already renamed.
    std::set<AST::Node::Ptr> m_localized;

    /// The named generate blocks dissolved so far: block name → the new
    /// name of each declaration it held. The blocks of one name
    /// share an entry, and the name is ambiguous for the other modules.
    Dissolved m_dissolved;
    std::set<std::string> m_ambiguous;

    /// Rewrites the hierarchical names that go through a dissolved block.
    void rename_block_references(const AST::Node::Ptr &node) const;
};

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse

#endif
