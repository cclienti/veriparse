// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_PASSES_TRANSFORMATIONS_SUBROUTINE_PORT_NORMALIZER
#define VERIPARSE_PASSES_TRANSFORMATIONS_SUBROUTINE_PORT_NORMALIZER

#include <veriparse/AST/nodes.hpp>
#include <veriparse/passes/transformations/transformation_base.hpp>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

/**
 * @brief Move the arguments a task or a function declares in its body
 * to its argument list.
 *
 * A subroutine states its arguments in the parentheses after its name
 * or as declarations in its body (IEEE 1800-2017 §13.3, §13.4; IEEE
 * 1364-2005 §10.2.1, §10.4.1). The two forms mean the same, and the
 * first is the one `get_args()` gives. After this pass every task and
 * function has it:
 *
 *     task t;                       task t(input [7:0] d, output reg q);
 *       input [7:0] d;         =>   ...
 *       output q;                   endtask
 *       reg q;
 *       ...
 *     endtask
 *
 * A variable or net declaration of the same name in the body gives the
 * argument its type and is removed with the direction declaration. The
 * arguments keep the order of their declarations, which is the order
 * of the actuals in a call. The argument is signed when either
 * declaration says so. A subroutine with an argument list is left as it
 * is, so a second run changes nothing; so is one whose argument types
 * read a parameter declared in its body, which the list would precede.
 */
class SubroutinePortNormalizer : public TransformationBase
{
public:
    SubroutinePortNormalizer() = default;
    virtual ~SubroutinePortNormalizer() = default;

private:
    virtual int process(AST::Node::Ptr node, AST::Node::Ptr parent) override;
};

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse

#endif
