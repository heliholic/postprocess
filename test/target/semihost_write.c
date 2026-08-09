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
 * Routes stdout/stderr to the debug host over semihosting, so CppUTest's own
 * reporting — printf-based, not routed through this project's own logging —
 * arrives on the process output ctest captures.
 *
 * Semihosting rather than the SWO trace port: the report and the run's exit
 * status then travel one channel, in order, to the same place, and a ctest
 * invocation needs nothing armed beforehand. SWO would want the trace clock
 * up, the funnel unlocked and capture running before the core resumes, and
 * delivers to a file alongside the process rather than to its output. The
 * cost is that every write halts the core while the host services it, which
 * for a few KB of test report is not worth optimising.
 *
 * Test image only: syscalls.c's _write() is weak for exactly this override,
 * and shipped firmware's is the always-fails stub.
 */

#include <sys/types.h>

#include "semihosting.h"

ssize_t _write(int fd, const void *buf, size_t count)
{
    (void)fd;

    /* A short count makes newlib retry the remainder. When no host is
     * listening semihostWrite() reports 0 delivered every time, which would
     * spin, so an unserviced write is claimed as complete instead: nothing is
     * reading it either way. */
    const size_t written = semihostWrite(buf, count);

    return (ssize_t)(written == 0U ? count : written);
}
