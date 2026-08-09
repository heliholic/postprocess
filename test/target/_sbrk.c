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
 * A real heap, for the test framework's own allocations.
 */

#include <stddef.h>

// Defined in STM32H743xI-ram.ld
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
