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
 * Routes stdout/stderr to the SWO console, so GoogleTest's own reporting —
 * printf-based, not routed through this project's own logging — is visible
 * without a debugger walking memory by hand. Test image only: syscalls.c's
 * _write() is weak for exactly this override, and shipped firmware's is
 * still the always-fails stub.
 */

#include <sys/types.h>

#include "core/console/console.h"

ssize_t _write(int fd, const void *buf, size_t count)
{
    (void)fd;

    /* consoleWrite() never blocks and drops what it can't deliver, so this
     * always claims full delivery — there is nothing a caller could usefully
     * do with a short count, and newlib retrying would just resend bytes
     * consoleWrite() already decided to drop. */
    consoleWrite(buf, count);
    return (ssize_t)count;
}
