// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include "../../helpers/helpers.hpp"
#include <veriparse/parser/verilog.hpp>
#include <veriparse/passes/analysis/output_check.hpp>
#include <veriparse/logger/logger.hpp>
#include <gtest/gtest.h>

using namespace Veriparse;

static TestHelpers test_helpers("lib/test/passes/analysis/testcases/");

#define PARSE_SV_SOURCE                                                                            \
    ENABLE_LOGGER;                                                                                 \
                                                                                                   \
    Parser::Verilog verilog;                                                                       \
    verilog.set_sv_mode(true);                                                                     \
    ASSERT_EQ(0, verilog.parse(test_helpers.get_sv_filename(test_name)));                          \
    AST::Node::Ptr source = verilog.get_source();                                                  \
    ASSERT_TRUE(source != nullptr)

// Every way a name is declared or reached binds: attribute-decorated
// declarations, inline enum items, non-ANSI subroutine arguments, the
// implicit return variable, genvars, named
// blocks and hierarchical names into them, constants in a dimension and in
// a cast size.
TEST(PassesAnalysis_OutputCheck, output_check_ok0)
{
    PARSE_SV_SOURCE;
    ASSERT_EQ(0, Passes::Analysis::OutputCheck::check(source));
}

// An undeclared identifier, function and task: one violation each.
TEST(PassesAnalysis_OutputCheck, output_check_undeclared0)
{
    PARSE_SV_SOURCE;
    ASSERT_EQ(3, Passes::Analysis::OutputCheck::check(source));
}

// A typedef, the reference to it and a package-scoped name.
TEST(PassesAnalysis_OutputCheck, output_check_type0)
{
    PARSE_SV_SOURCE;
    ASSERT_EQ(3, Passes::Analysis::OutputCheck::check(source));
}

// A variable in a dimension and in a cast size.
TEST(PassesAnalysis_OutputCheck, output_check_const0)
{
    PARSE_SV_SOURCE;
    ASSERT_EQ(2, Passes::Analysis::OutputCheck::check(source));
}

// A path into a named block ends on a name the block declares: one legal
// reference, one violation.
TEST(PassesAnalysis_OutputCheck, output_check_path0)
{
    PARSE_SV_SOURCE;
    ASSERT_EQ(1, Passes::Analysis::OutputCheck::check(source));
}

// A kept loop whose header declares its variable is self-contained.
TEST(PassesAnalysis_OutputCheck, output_check_loop0)
{
    PARSE_SV_SOURCE;
    ASSERT_EQ(0, Passes::Analysis::OutputCheck::check(source));
}

// A path may start at the name of the module that holds it: one legal
// reference, one violation.
TEST(PassesAnalysis_OutputCheck, output_check_module_root0)
{
    PARSE_SV_SOURCE;
    ASSERT_EQ(1, Passes::Analysis::OutputCheck::check(source));
}

// A block name declared twice among the items of a module and twice among
// the statements of a block: one violation each.
TEST(PassesAnalysis_OutputCheck, output_check_block_twice0)
{
    PARSE_SV_SOURCE;
    ASSERT_EQ(2, Passes::Analysis::OutputCheck::check(source));
}

// A path through a kept instance that shares its name with a block
// elsewhere is left to the instance.
TEST(PassesAnalysis_OutputCheck, output_check_instance_path0)
{
    PARSE_SV_SOURCE;
    ASSERT_EQ(0, Passes::Analysis::OutputCheck::check(source));
}
