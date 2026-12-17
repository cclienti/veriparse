// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti

// A C++ model with one name per variable, against a source that declares
// the same names in every scope: all the inputs are checked.

#include "cosim_helpers.hpp"

#include "Vscope_names.h"

#include <gtest/gtest.h>

#include <cstdint>

namespace
{

TEST(ScopeNamesCosim, EachKindOfScope)
{
    Vscope_names dut;
    for(unsigned int value = 0; value < 256; ++value) {
        const auto byte = [](unsigned int v) { return static_cast<unsigned int>(v & 0xffu); };
        const unsigned int x = value;
        const unsigned int t = byte(x + 3);
        dut.x = static_cast<uint8_t>(x);
        dut.eval();

        EXPECT_EQ(dut.y_function, byte((x ^ 9u) + (t + 1) + 3)) << "x=" << x;
        EXPECT_EQ(dut.y_localparam, byte((byte(x + 4) ^ 6u) + 4)) << "x=" << x;
        EXPECT_EQ(dut.y_block, byte(x + 1 + 3)) << "x=" << x;
        EXPECT_EQ(dut.y_index, byte(x + 0 + 1 + 2 + 5)) << "x=" << x;
        EXPECT_EQ(dut.y_enum, byte(x + 1 + 2)) << "x=" << x;
        EXPECT_EQ(dut.y_type, byte((((x & 0xfu) << 4) | (x >> 4)) + t)) << "x=" << x;
        EXPECT_EQ(dut.y_branch, byte((x ^ 0x5au) + t)) << "x=" << x;
        EXPECT_EQ(dut.y_generate, byte(x + 1 + 3)) << "x=" << x;
        EXPECT_EQ(dut.y_loop, byte((x ^ byte(x + 1)) + x + 1)) << "x=" << x;
    }
}

} // namespace
