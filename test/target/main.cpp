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
 * No boardInit()/rtosStart() — this runs before chSysInit(), matching the
 * host tests. CppUTest's reporting reaches the host over semihosting
 * (semihost_write.c), and so does the run's exit status — see semihostExit()
 * below, which is what gives ctest a pass/fail.
 *
 * Separate from test/main.cpp, which the host runner uses: there is no argv
 * here to forward, and main() must never return.
 */

#include <cstdio>

#include <CppUTest/CommandLineTestRunner.h>

#include "semihosting.h"

int main()
{
    /* Proof of life ahead of anything CppUTest emits: the first check that
     * stdout reaches the host at all */
    std::fputs("TARGET TEST STARTED\n", stdout);
    std::fflush(stdout);

    /* -v: name every test as it runs. The console is a one-way stream with no
     * way to ask afterwards which case a failure came from, so the running
     * commentary is the only record of what happened before a hang. */
    static const char *const argv[] = { "rfx_target_tests", "-v" };

    /* volatile so a debugger halting here can still read the result out of
     * the frame by hand, without semihosting in the picture. */
    volatile int result = CommandLineTestRunner::RunAllTests(2, argv);

    /* The completion signal: hands the suite's result to whatever is driving
     * the debug port and does not return. tools/target-test.py turns it into
     * the process exit code ctest reads. */
    semihostExit(result);

    /* Only reached when nothing is servicing semihosting — the BKPT above
     * faults instead of exiting. Park rather than run off the end of main(),
     * so the state at the end of the run stays inspectable. */
    FOREVER __NOP();
}
