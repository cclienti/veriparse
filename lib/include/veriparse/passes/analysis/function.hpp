// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_PASSES_ANALYSIS_FUNCTION
#define VERIPARSE_PASSES_ANALYSIS_FUNCTION

#include <vector>
#include <map>
#include <string>

#include <veriparse/AST/node_cast.hpp>
#include <veriparse/AST/nodes.hpp>

#include <veriparse/passes/analysis/search.hpp>

namespace Veriparse
{
namespace Passes
{
namespace Analysis
{

class Function : public Search<AST::NodeType::Module, AST::NodeType::Task>
{
public:
    Function() = delete;

    /**
     * Return all input, output and inout port nodes.
     */
    static AST::Arg::ListPtr get_ioport_nodes(AST::Node::Ptr node);

    /**
     * Return all input, output and inout port nodes.
     */
    static AST::Arg::ListPtr get_iodir_nodes(AST::Node::Ptr node);

    /**
     * Return all input, output and inout port names.
     */
    static std::vector<std::string> get_iodir_names(AST::Node::Ptr node);

    /**
     * Return all declared variable nodes except genvar.
     */
    static AST::Declaration::ListPtr get_variable_nodes(AST::Node::Ptr node);

    /**
     * Return all declared variable names except genvar.
     */
    static std::vector<std::string> get_variable_names(AST::Node::Ptr node);

    /**
     * Return true when a call of the function can be evaluated in a frame
     * of its own: its arguments are inputs, it assigns its own names
     * only, and it is automatic, or static with nothing in its
     * declaration that makes a call depend on an earlier one (no variable
     * written static, no initial value). A static function that reads a
     * variable before writing it is not seen here: the interpreter leaves
     * such a call un-evaluated.
     */
    static bool is_like_automatic(const AST::Function::Ptr &node);
};

} // namespace Analysis
} // namespace Passes
} // namespace Veriparse

#endif
