// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_PASSES_TRANSFORMATIONS_FSM_LOCAL_TYPES
#define VERIPARSE_PASSES_TRANSFORMATIONS_FSM_LOCAL_TYPES

#include <veriparse/passes/transformations/transformation_base.hpp>

#include <map>
#include <set>
#include <string>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

/**
 * @brief Write the types of the locals of a marked process, and of the
 * arguments and locals of the tasks it calls, without the name of another
 * one (ADR-0030 §5).
 *
 * The lowering declares the registers and the temporaries of the machine in
 * the module, with the type of the local they stand for. In
 * `logic [$bits(a)-1:0] t`, `a` may be an argument: the module has no
 * declaration for it, only storage under another name, a wire, or nothing.
 * A size query (IEEE 1800-2017 §20.6.2, §20.7) becomes the size of the
 * declared type of `a`: a number, or an expression when the type reads a
 * parameter that is kept. Any other read is refused.
 *
 * The names are unique in the module by then (ScopeResolution). The pass also
 * moves the arguments that a task declares in its body to its list
 * (SubroutinePortNormalizer), where the stages after it read them.
 */
class FsmLocalTypes : public TransformationBase
{
private:
    /**
     * @return zero on success
     */
    int process(AST::Node::Ptr node, AST::Node::Ptr parent) override;

    int process_module(const AST::Module::Ptr &module);
    int process_task(const AST::Task::Ptr &task);

    /// Rewrite the declarations under @p node, in their order.
    int process_locals(const AST::Node::Ptr &node);

    int process_declaration(const AST::Declaration::Ptr &declaration);
    int process_dimension(const AST::Node::Ptr &node, const AST::Node::Ptr &parent,
                          const std::string &name);

    /// What @p query gives for the local @p local, nullptr when it is no
    /// size query of a packed type.
    static AST::Node::Ptr size_of(const AST::SystemCall::Ptr &query,
                                  const AST::Declaration::Ptr &local);

    /// The local or the argument that @p node reads, nullptr if none.
    AST::Declaration::Ptr local_read(const AST::Node::Ptr &node) const;

    /// In the operand of `$bits`, put a constant of the same width in place
    /// of a local, or of a select of one.
    void replace_by_width(const AST::Node::Ptr &node, const AST::Node::Ptr &parent) const;

    /// The locals and arguments seen, by name.
    std::map<std::string, AST::Declaration::Ptr> m_locals;
};

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse

#endif
