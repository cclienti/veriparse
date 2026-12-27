// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/resolve_module.hpp>
#include <veriparse/passes/transformations/module_io_normalizer.hpp>
#include <veriparse/passes/transformations/parameter_inliner.hpp>
#include <veriparse/passes/transformations/type_param_inliner.hpp>
#include <veriparse/passes/transformations/localparam_inliner.hpp>
#include <veriparse/passes/transformations/constant_select_naming.hpp>
#include <veriparse/passes/transformations/constant_folding.hpp>
#include <veriparse/passes/transformations/enum_elaboration.hpp>
#include <veriparse/passes/transformations/enum_inliner.hpp>
#include <veriparse/passes/transformations/typedef_inliner.hpp>
#include <veriparse/passes/transformations/struct_lowering.hpp>
#include <veriparse/passes/transformations/loop_unrolling.hpp>
#include <veriparse/passes/transformations/scope_elevator.hpp>
#include <veriparse/passes/transformations/declaration_hoisting.hpp>
#include <veriparse/passes/transformations/scope_resolution.hpp>
#include <veriparse/passes/transformations/branch_selection.hpp>
#include <veriparse/passes/transformations/generate_removal.hpp>
#include <veriparse/passes/transformations/hier_call_resolution.hpp>
#include <veriparse/passes/transformations/fsm_assertion_lowering.hpp>
#include <veriparse/passes/transformations/implicit_fsm_elaboration.hpp>
#include <veriparse/passes/transformations/variable_folding.hpp>
#include <veriparse/passes/transformations/deadcode_elimination.hpp>
#include <veriparse/passes/transformations/module_instance_normalizer.hpp>
#include <veriparse/passes/analysis/module.hpp>
#include <veriparse/misc/string_utils.hpp>
#include <veriparse/logger/logger.hpp>

#include <algorithm>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

ResolveModule::ResolveModule(bool deadcode_elimination, bool fsm_elaboration,
                             ImplicitFsmElaboration::FsmReport *fsm_report)
    : m_deadcode_elimination(deadcode_elimination), m_fsm_elaboration(fsm_elaboration),
      m_fsm_report(fsm_report)
{
}

ResolveModule::ResolveModule(const AST::ParamArg::ListPtr &paramlist_inst,
                             const Analysis::Module::ModulesMap &modules_map,
                             bool deadcode_elimination, bool fsm_elaboration,
                             ImplicitFsmElaboration::FsmReport *fsm_report,
                             const Analysis::Module::InterfacesMap &interfaces_map,
                             const FsmOptions &fsm_options)
    : m_paramlist_inst(paramlist_inst), m_modules_map(modules_map),
      m_interfaces_map(interfaces_map), m_deadcode_elimination(deadcode_elimination),
      m_fsm_elaboration(fsm_elaboration), m_fsm_report(fsm_report), m_fsm_options(fsm_options)
{
}

int ResolveModule::process(AST::Node::Ptr node, AST::Node::Ptr parent)
{
    if(ModuleIONormalizer().run(node)) {
        LOG_ERROR_N(node) << "Failed to normalized module I/Os";
        return 1;
    }

    // Before ScopeElevator dissolves the block an attribute stands on.
    if(LoopUnrolling::check_no_unroll(node)) {
        return 1;
    }

    // Before any name is replaced and any statement moved: the passes below
    // take a name for a declaration (ADR-0030 §2).
    ScopeResolution scope_resolution;
    if(scope_resolution.run(node)) {
        LOG_ERROR_N(node) << "Failed to resolve the names of the inner scopes";
        return 1;
    }
    m_renamed_locals = scope_resolution.renamed();

    Analysis::Module::FunctionMap function_map;
    if(Analysis::Module::get_function_dictionary(node, function_map)) {
        return 1;
    }

    // Type parameters reduce to typedefs first (ADR-0010): ParameterInliner
    // then sees no TypeParam, and the type-actual ParamArgs stay unmatched.
    if(TypeParamInliner(m_paramlist_inst).run(node)) {
        LOG_ERROR_N(node) << "Failed to inline type parameters";
        return 1;
    }

    ConstantSelectNaming::Names parameter_names;
    ParameterInliner parameter_inliner(m_paramlist_inst);
    if(parameter_inliner.run(node)) {
        LOG_ERROR_N(node) << "Failed to inline parameters";
        return 1;
    }
    ConstantSelectNaming::record(parameter_inliner.inlined(), parameter_names);

    LocalparamInliner localparam_inliner;
    if(localparam_inliner.run(node)) {
        LOG_ERROR_N(node) << "Failed to inline local parameters";
        return 1;
    }
    ConstantSelectNaming::record(localparam_inliner.inlined(), parameter_names);

    if(ConstantFolding(function_map).run(node)) {
        LOG_ERROR_N(node) << "Failed to fold constants";
        return 1;
    }

    if(EnumElaboration().run(node)) {
        LOG_ERROR_N(node) << "Failed to elaborate enums";
        return 1;
    }

    if(EnumInliner().run(node)) {
        LOG_ERROR_N(node) << "Failed to inline enums";
        return 1;
    }

    if(TypedefInliner().run(node)) {
        LOG_ERROR_N(node) << "Failed to inline typedefs";
        return 1;
    }

    if(StructLowering().run(node)) {
        LOG_ERROR_N(node) << "Failed to lower packed aggregates";
        return 1;
    }

    if(ScopeElevator().run(node)) {
        LOG_ERROR_N(node) << "Failed to remove nested blocks";
        return 1;
    }

    // The jumps and the waits in the action of an assertion are those of an
    // `if` for the passes below (ADR-0014 §6.5).
    if(m_fsm_elaboration && FsmAssertionLowering().run(node)) {
        LOG_ERROR_N(node) << "Failed to lower the assertions of the marked processes";
        return 1;
    }

    LoopUnrolling unrolling;
    unrolling.set_fsm_lowering(m_fsm_elaboration);
    if(unrolling.run(node)) {
        LOG_ERROR_N(node) << "Failed to unroll loops";
        return 1;
    }

    BranchSelection branch_selection(function_map);
    if(branch_selection.run(node)) {
        LOG_ERROR_N(node) << "Failed to select branches";
        return 1;
    }
    m_dissolved = branch_selection.dissolved();
    m_ambiguous_blocks = branch_selection.ambiguous();

    if(GenerateRemoval().run(node)) {
        LOG_ERROR_N(node) << "Failed to select branches";
        return 1;
    }

    // Hierarchical subroutine calls resolve after the branch and generate
    // pruning (a call in discarded text must not error) and after the loop
    // unrolling (every cloned site resolves to the one spliced definition),
    // and before the FSM lowering, which then sees only local calls
    // (ADR-0015 §3.1).
    HierCallResolution hier_calls(m_interfaces_map);
    if(hier_calls.run(node)) {
        LOG_ERROR_N(node) << "Failed to resolve hierarchical subroutine calls";
        return 1;
    }

    // A spliced clone is new text landing after the declaration-normalizing
    // passes already ran: run them again so an inline enum, a packed
    // aggregate, a nested scope or a bounded loop in the clone lowers
    // exactly as local text did, and rebuild the function dictionary so a
    // spliced function folds like a local one.
    if(hier_calls.spliced()) {
        if(LoopUnrolling::check_no_unroll(node)) {
            return 1;
        }
        // The names of the clone are those of the interface's scopes: they
        // are made unique among those of the module (ADR-0030 §3).
        if(ScopeResolution(hier_calls.spliced_names()).run(node)) {
            LOG_ERROR_N(node) << "Failed to resolve the names of a spliced subroutine";
            return 1;
        }
        if(EnumElaboration().run(node)) {
            LOG_ERROR_N(node) << "Failed to elaborate enums";
            return 1;
        }
        if(EnumInliner().run(node)) {
            LOG_ERROR_N(node) << "Failed to inline enums";
            return 1;
        }
        if(TypedefInliner().run(node)) {
            LOG_ERROR_N(node) << "Failed to inline typedefs";
            return 1;
        }
        if(StructLowering().run(node)) {
            LOG_ERROR_N(node) << "Failed to lower packed aggregates";
            return 1;
        }
        if(ScopeElevator().run(node)) {
            LOG_ERROR_N(node) << "Failed to remove nested blocks";
            return 1;
        }
        LoopUnrolling spliced_unrolling;
        spliced_unrolling.set_fsm_lowering(m_fsm_elaboration);
        if(spliced_unrolling.run(node)) {
            LOG_ERROR_N(node) << "Failed to unroll loops";
            return 1;
        }
        function_map.clear();
        if(Analysis::Module::get_function_dictionary(node, function_map)) {
            return 1;
        }
    }

    // The blocks dissolved above left their declarations where they stood.
    if(DeclarationHoisting().run(node)) {
        LOG_ERROR_N(node) << "Failed to order the declarations of the blocks";
        return 1;
    }

    // ADR-0014 §10.3: the FSM lowering sits after the passes that normalise
    // declarations and flatten loops, and before the folding that cleans the
    // generated machine. Per-tool opt-in, like SynthesizableCheck.
    if(m_fsm_elaboration) {
        if(ImplicitFsmElaboration(m_fsm_report, &m_modules_map, m_fsm_options).run(node)) {
            LOG_ERROR_N(node) << "Failed to elaborate the marked FSM processes";
            return 1;
        }
    }

    if(ConstantFolding(function_map).run(node)) {
        LOG_ERROR_N(node) << "Failed to fold constants";
        return 1;
    }

    if(VariableFolding(function_map).run(node)) {
        LOG_ERROR_N(node) << "Failed to fold variables";
        return 1;
    }

    if(m_deadcode_elimination) {
        if(DeadcodeElimination().run(node)) {
            LOG_ERROR_N(node) << "Failure to remove dead code";
            return 1;
        }
    }

    // Once everything that folds has folded: a select still applied to a
    // constant reads a parameter with a signal.
    if(ConstantSelectNaming(parameter_names).run(node)) {
        LOG_ERROR_N(node) << "Failed to name the constants read by a select";
        return 1;
    }

    if(ModuleInstanceNormalizer(m_modules_map).run(node)) {
        LOG_ERROR_N(node) << "Failed to normalize module's instances";
        return 1;
    }

    return 0;
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
