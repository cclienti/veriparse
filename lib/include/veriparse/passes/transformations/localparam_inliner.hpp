// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_PASSES_TRANSFORMATIONS_LOCALPARAM_INLINER
#define VERIPARSE_PASSES_TRANSFORMATIONS_LOCALPARAM_INLINER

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

class LocalparamInliner : public TransformationBase
{
public:
    LocalparamInliner();

    /**
     * @return the parameters the last run replaced by their value
     */
    const std::map<std::string, AST::Node::Ptr> &inlined() const { return m_inlined; }

private:
    /**
     * @return zero on success
     */
    virtual int process(AST::Node::Ptr node, AST::Node::Ptr parent) override;

private:
    /**
     * Inline localparams rvalue in all others parameters. The
     * algorithm is in O(n^2). For each localparam, we replace
     * the localparam rvalue in all other localparams.
     *
     * If there is circular dependencies, the method will
     * fail.
     *
     * @return zero on success.
     */
    int resolve_localparamlist();

    /**
     * Remove the localparam using its name.
     * @return zero on success.
     */
    int remove_localparam(const AST::Node::Ptr &node, const std::string &name,
                          const AST::Node::Ptr &parent);

private:
    /// The functions of the module, to evaluate a value that calls one.
    Analysis::Module::FunctionMap m_functions;
    /// The names declared real in the module: no size cast converts one.
    std::set<std::string> m_real_names;
    AST::Param::ListPtr m_localparamlist;
    /// The localparams that stay declared: their type cannot be given to
    /// their value here (ADR-0026).
    std::set<std::string> m_declared;
    /// The parameters still declared in the module: the kept ones.
    std::set<std::string> m_parameters;
    std::map<std::string, AST::Node::Ptr> m_inlined;
};

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse

#endif
