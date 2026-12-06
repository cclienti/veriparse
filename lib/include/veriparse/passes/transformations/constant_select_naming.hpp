// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_PASSES_TRANSFORMATIONS_CONSTANT_SELECT_NAMING
#define VERIPARSE_PASSES_TRANSFORMATIONS_CONSTANT_SELECT_NAMING

#include <veriparse/AST/nodes.hpp>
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
 * Give a name to the constant a select is left applied to (ADR-0026).
 *
 * A parameter read with a constant index folds to the bits selected. Read
 * with a signal (`K[i]`), the inlined value leaves a select on a constant,
 * which Verilog-1364 has no form for and which the common tools refuse in
 * SystemVerilog too, written on a concatenation or not. The constant is
 * declared as a localparam of the module and the select reads that name.
 */
class ConstantSelectNaming : public TransformationBase
{
public:
    /// The text of a parameter value against the name of the parameter.
    using Names = std::map<std::string, std::string>;

    /**
     * @param names the parameters inlined in the module: a constant that is
     * the value of one takes its name back.
     */
    explicit ConstantSelectNaming(const Names &names = Names());

    /**
     * Record in @p names the values of @p inlined, a map of the parameters
     * an inliner replaced by their value.
     */
    static void record(const std::map<std::string, AST::Node::Ptr> &inlined, Names &names);

private:
    /**
     * @return zero on success
     */
    virtual int process(AST::Node::Ptr node, AST::Node::Ptr parent) override;

    void name_operands(const AST::Node::Ptr &node);

    AST::Node::Ptr declare(const AST::Node::Ptr &constant);

private:
    Names m_names;
    /// The text of a constant against the localparam declared for it.
    Names m_declared;
    std::set<std::string> m_identifiers;
    AST::Node::ListPtr m_localparams;
};

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse

#endif
