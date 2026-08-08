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

/*
 * Phase 0 spike: does GoogleTest boot and run on target at all. No
 * boardInit()/rtosStart() — this runs before chSysInit(), matching today's
 * host tests, and no console or exit-signal channel exists yet. `result` is
 * inspected by hand over GDB once halted in the loop below.
 */

#include <gtest/gtest.h>

int main()
{
    /* volatile: -Og would otherwise discard this the moment nothing reads it
     * back, and nothing does yet — it exists to be read by hand over GDB. */
    [[maybe_unused]] volatile int result = RUN_ALL_TESTS();

    for (;;) {
        asm volatile("nop" ::: "memory");
    }
}
