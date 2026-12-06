// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_PASSES_ANALYSIS_OUTPUT_CHECK
#define VERIPARSE_PASSES_ANALYSIS_OUTPUT_CHECK

#include <veriparse/AST/nodes.hpp>

namespace Veriparse
{
namespace Passes
{
namespace Analysis
{

/**
 * @brief Verify that a flattened module is self-contained (ADR-0021).
 *
 * The transformation passes each promise a post-condition (no typedef is
 * left, every parameter is substituted, ...). This pass checks the sum of
 * them on the result, so a pass that leaves something behind fails the run
 * instead of emitting text another tool rejects:
 *
 *  - every identifier, function call and task call binds to a declaration
 *    visible from where it is written (IEEE 1800-2017 §23.9);
 *  - no user-defined type name, typedef, import or package-scoped name is
 *    left;
 *  - the size of a size cast and the bounds of a dimension read constants
 *    only (§6.24.1, §7.4): parameters, genvars and loop variables, constant
 *    function calls, system functions.
 *
 * It mutates nothing.
 */
class OutputCheck
{
public:
    OutputCheck() = delete;

    /**
     * @brief Check a flattened design tree (a module, or any node holding
     * modules). Every violation is reported via the logger.
     *
     * @return the number of violations found (0 ⇒ self-contained).
     */
    static int check(const AST::Node::Ptr &node);
};

} // namespace Analysis
} // namespace Passes
} // namespace Veriparse

#endif
