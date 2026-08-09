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
 * Strong overrides for the weak stubs in src/core/syscalls/syscalls.c.
 * The test image needs a real heap and a stdout that reaches the debug host.
 */

#include <stddef.h>
#include <sys/types.h>

#include "semihosting.h"

/* Defined in STM32H743xI-ram.ld */
extern char __heap_start;
extern char __heap_end;

static char *brk = &__heap_start;

void *_sbrk(ptrdiff_t increment)
{
    char *prev = brk;

    if (prev + increment > &__heap_end) {
        return (void *)-1;
    }

    brk += increment;
    return prev;
}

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
 */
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
