// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_PASSES_TRANSFORMATIONS_CONSTANT_FOLDING
#define VERIPARSE_PASSES_TRANSFORMATIONS_CONSTANT_FOLDING

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <veriparse/passes/transformations/transformation_base.hpp>
#include <veriparse/passes/analysis/module.hpp>
#include <veriparse/AST/nodes.hpp>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

class ConstantFolding : public TransformationBase
{
public:
    using FunctionMap = Analysis::Module::FunctionMap;

    ConstantFolding() = default;

    ConstantFolding(const FunctionMap &function_map);

    /**
     * @return zero on success
     */
    virtual int run(AST::Node::Ptr node) override;

private:
    /**
     * @return zero on success
     */
    virtual int process(AST::Node::Ptr node, AST::Node::Ptr parent) override;

    /**
     * Record the width of the variables and nets declared under @p node
     * with a constant width, each under its name.
     */
    void collect_widths(const AST::Node::Ptr &node);

    /**
     * Fold the source of an assignment to a destination whose width is
     * known: it is evaluated at the wider of the two widths.
     */
    void fold_assigned(const AST::Rvalue::Ptr &rvalue, std::uint64_t width);

    /**
     * @return true and the width of the destination, when @p lvalue is a
     * variable or a net of a known width, written whole
     */
    bool destination_width(const AST::Lvalue::Ptr &lvalue, std::uint64_t &width) const;

private:
    FunctionMap m_function_map;
    /// Name → width. A name declared more than once has no entry.
    std::map<std::string, std::uint64_t> m_widths;
    std::set<std::string> m_ambiguous;
};

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse

#endif
