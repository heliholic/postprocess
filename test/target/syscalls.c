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
#include <unistd.h>
#include <sys/types.h>

#include "core/modules/itm/itm.h"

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
 * Routes stdout to ITM stimulus port 0 and stderr to port 1.
 * test/target/target_test.py decodes the SWO capture and writes those ports to
 * the process's stdout and stderr. This is the report a human reads; the run's
 * progress and its verdict travel beside it as records on port 15
 * (test/target/events.h).
 *
 * Claiming a short or dropped write as complete avoids spinning when TER is
 * clear or capture is not armed — nothing is reading the bytes either way.
 */
ssize_t _write(int fd, const void *buf, size_t count)
{
    const size_t port = (fd == STDOUT_FILENO) ? 0U : 1U;

    ITM_SendBuf(port, buf, count);
    return (ssize_t)count;
}
