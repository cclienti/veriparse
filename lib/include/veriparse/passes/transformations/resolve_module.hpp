// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_PASSES_TRANSFORMATIONS_RESOLVE_MODULE
#define VERIPARSE_PASSES_TRANSFORMATIONS_RESOLVE_MODULE

#include <veriparse/AST/nodes.hpp>
#include <veriparse/passes/transformations/transformation_base.hpp>
#include <veriparse/passes/transformations/implicit_fsm_elaboration.hpp>
#include <veriparse/passes/transformations/branch_selection.hpp>
#include <veriparse/passes/transformations/scope_resolution.hpp>
#include <veriparse/passes/analysis/module.hpp>
#include <set>
#include <string>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

class ResolveModule : public TransformationBase
{
public:
    ResolveModule(bool deadcode_elimination = true, bool fsm_elaboration = false,
                  ImplicitFsmElaboration::FsmReport *fsm_report = nullptr);

    ResolveModule(const AST::ParamArg::ListPtr &paramlist_inst,
                  const Analysis::Module::ModulesMap &modules_map, bool deadcode_elimination = true,
                  bool fsm_elaboration = false,
                  ImplicitFsmElaboration::FsmReport *fsm_report = nullptr,
                  const Analysis::Module::InterfacesMap &interfaces_map = {},
                  const FsmOptions &fsm_options = {});

    /**
     * @return the named generate blocks the last run dissolved, each with
     * the name its declarations were given (BranchSelection::dissolved)
     */
    const BranchSelection::Dissolved &dissolved() const { return m_dissolved; }

    /**
     * @return the block names the last run dissolved more than once
     */
    const std::set<std::string> &ambiguous_blocks() const { return m_ambiguous_blocks; }

    /**
     * @return the names the last run gave the blocks, and the declarations of
     * the blocks and of the subroutines, before any other change: those of
     * dissolved() are made from them (ScopeResolution::renamed)
     */
    const ScopeResolution::Renamed &renamed_locals() const { return m_renamed_locals; }

private:
    /**
     * @return zero on success
     */
    virtual int process(AST::Node::Ptr node, AST::Node::Ptr parent) override;

private:
    AST::ParamArg::ListPtr m_paramlist_inst;
    BranchSelection::Dissolved m_dissolved;
    std::set<std::string> m_ambiguous_blocks;
    ScopeResolution::Renamed m_renamed_locals;
    Analysis::Module::ModulesMap m_modules_map;

    /// Interface definitions, for resolving hierarchical subroutine calls
    /// through interface ports (ADR-0015 §3).
    Analysis::Module::InterfacesMap m_interfaces_map;

    const bool m_deadcode_elimination;

    /// ADR-0014 §10.3: the FSM lowering is a per-tool opt-in — verilower
    /// enables it, veriflat's pipeline is unchanged.
    const bool m_fsm_elaboration = false;

    /// §10.2: where the lowering records its state maps, null when nobody
    /// asked.
    ImplicitFsmElaboration::FsmReport *const m_fsm_report = nullptr;

    /// §10.4: the optional transformations of the lowered machines.
    const FsmOptions m_fsm_options;
};

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse

#endif
