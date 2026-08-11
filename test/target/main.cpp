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
 * host tests. CppUTest's reporting reaches the host over SWO/ITM (syscalls.c),
 * and the run's own progress and verdict go out beside it as records on a
 * channel of their own (events.h), the last of which is what ends the run.
 *
 * Separate from test/main.cpp, which the host runner uses: the argv is read
 * out of memory rather than passed in, and main() must never return.
 */

#include <cstdio>

#include "core/common/core.h"

#include "argparse.h"
#include "events.h"

/* argv[0] plus the flags CppUTest itself accepts. Static, but the tokens
 * readTestArgs() fills it with are not: they point into .test_data, which is
 * only firmware's BDMA pool going unclaimed, so they are read first thing and
 * are the runner's to copy (argparse.h). */
static constexpr int argvMax = 16;
static const char *argv[argvMax];

int main()
{
    /* Proof of life ahead of anything CppUTest emits: the first check that
     * SWO/ITM reaches the host at all. */
    std::fputs("TARGET TEST STARTED\n", stdout);
    std::fflush(stdout);

    /* The arguments the wrapper was invoked with, read straight out of memory
     * (argparse.h). Nothing stamped the area for a hand-driven session, and
     * then the suite runs unfiltered. */
    const int argc = readTestArgs(argv, argvMax);

    /* Run the tests. */
    const int result = runTests(argc, argv);

    /* The completion signal, and the last thing the host hears from this run.
     * test/target/target_test.py turns it into the process exit code ctest
     * reads, and stops OpenOCD on the strength of it. */
    reportExit(result);

    /* Stopping here leaves the state at the end of the run where
     * a debugger can still reach it. */
    FOREVER_LOOP();
}
