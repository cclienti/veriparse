// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_PASSES_TRANSFORMATIONS_PARAMETER_INLINER
#define VERIPARSE_PASSES_TRANSFORMATIONS_PARAMETER_INLINER

#include <veriparse/passes/analysis/module.hpp>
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

class ParameterInliner : public TransformationBase
{
public:
    ParameterInliner();

    /**
     * Constructor
     *
     * The parameter "paramlist_inst" is a list of ParamArg. The
     * ParamArg::value can be a rvalue node or directly an expression.
     */
    ParameterInliner(AST::ParamArg::ListPtr paramlist_inst);

    /**
     * @return the parameters the last run replaced by their value
     */
    const std::map<std::string, AST::Node::Ptr> &inlined() const { return m_inlined; }

private:
    /**
     * @return zero on success
     */
    virtual int process(AST::Node::Ptr node, AST::Node::Ptr parent) override;

    /**
     * Inline parameters rvalue in all others parameters. The algorithm is
     * in O(n^2). For each parameter, we replace the parameter rvalue
     * in all other parameters.
     *
     * If m_paramlist_inst is null, it uses the parameters default values
     *
     * If there is circular dependencies, the method will fail.
     *
     * @return zero on success.
     */
    int resolve_paramlist();

    /**
     * @return true when the caller asked to keep the parameter @p name
     * symbolic: it is listed without a value.
     */
    bool is_kept(const std::string &name) const;

    /**
     * @return the names of the parameters that stay declared: the kept
     * ones, and those that could not take their type.
     */
    std::set<std::string> kept_names() const;

    /**
     * Turn the parameters that stay declared into localparams of the
     * module body.
     * @return zero on success.
     */
    int declare_local(const AST::Node::Ptr &node);

    /**
     * Remove the parameter using its name.
     * @return zero on success.
     */
    int remove_parameter(AST::Node::Ptr node, std::string name, AST::Node::Ptr parent = nullptr);

private:
    /// The functions of the module, to evaluate a value that calls one.
    Analysis::Module::FunctionMap m_functions;
    /// The names declared real in the module: no size cast converts one.
    std::set<std::string> m_real_names;
    AST::Param::ListPtr m_paramlist;
    AST::ParamArg::ListPtr m_paramlist_inst;
    /// The parameters that stay declared: their type cannot be given to
    /// their value here (ADR-0026).
    std::set<std::string> m_declared;
    std::map<std::string, AST::Node::Ptr> m_inlined;
};

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse

#endif
