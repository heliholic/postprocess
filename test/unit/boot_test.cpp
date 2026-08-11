/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This file is part of RFX Firmware.
 *
 * Copyright (C) 2026 Rotorflight Project.
 *
 * RFX Firmware is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the Free
 * Software Foundation, either version 3 of the License, or (at your option)
 * any later version.
 *
 * RFX Firmware is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program. If not, see <https://www.gnu.org/licenses/>.
 */

/// Covers the on-target image itself: that it reached main() on the silicon,
/// that the framework runs there, and that a result travels back to the host.
/// Every other test in this tree has a unit of src/ for its subject, so this
/// is the one that fails when the harness is broken rather than the code under
/// test. TARGET-only: on the host there is no image to speak of.

#include <CppUTest/TestHarness.h>

TEST_GROUP(Boot){};

TEST(Boot, TheImageRuns)
{
    LONGS_EQUAL(1, 1);
}
