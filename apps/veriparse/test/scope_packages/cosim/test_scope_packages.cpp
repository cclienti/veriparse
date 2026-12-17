// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti

// A C++ model with the value of each constant written out, against a source
// where every scope hides the name it reads from a package.

#include "cosim_helpers.hpp"

#include "Vscope_packages.h"

#include <gtest/gtest.h>

#include <cstdint>

namespace
{

TEST(ScopePackagesCosim, EachKindOfScope)
{
    Vscope_packages dut;
    for(unsigned int x = 0; x < 256; ++x) {
        const auto byte = [](unsigned int v) { return static_cast<unsigned int>(v & 0xffu); };
        dut.x = static_cast<uint8_t>(x);
        dut.eval();

        EXPECT_EQ(dut.y_localparam, byte(x + 9 + 5)) << "x=" << x;
        EXPECT_EQ(dut.y_variable, byte((x ^ 0x21u) + 5)) << "x=" << x;
        EXPECT_EQ(dut.y_index, byte(x + 0 + 1 + 2 + 3 * 5)) << "x=" << x;
        EXPECT_EQ(dut.y_depends, byte(x + 6 + x + 5)) << "x=" << x;
        EXPECT_EQ(dut.y_function, byte(x + 5)) << "x=" << x;
        EXPECT_EQ(dut.y_task, byte((x << 1) + 1)) << "x=" << x;
        EXPECT_EQ(dut.y_generate, byte(x + 7) ^ 5u) << "x=" << x;
        EXPECT_EQ(dut.y_size, ((x & 0xfu) << 2) | (x & 0x3u)) << "x=" << x;
        EXPECT_EQ(dut.y_type, byte(x + 3 + 8)) << "x=" << x;
        EXPECT_EQ(dut.y_call, byte((x ^ 5u) + 3) ^ 0x30u) << "x=" << x;
    }
}

} // namespace
