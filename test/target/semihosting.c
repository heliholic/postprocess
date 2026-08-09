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
 * The ABI is ARM's "Semihosting for AArch32 and AArch64" (IHI 0042):
 * operation number in r0, a single argument or a pointer to a block of them in
 * r1, `bkpt 0xAB` to trap to the host. r0 carries the result back.
 */

#include "semihosting.h"

#define SYS_OPEN          0x01U
#define SYS_WRITE         0x05U
#define SYS_EXIT_EXTENDED 0x20U

/* SYS_OPEN mode 4 is fopen()'s "w". Paired with the reserved filename ":tt" it
 * means the host's own stdout rather than a file on its disk. */
#define OPEN_W 4U

/* The run ended on its own terms, as opposed to hitting a fault. The exit
 * status travels beside it — see semihostExit(). */
#define ADP_STOPPED_APPLICATION_EXIT 0x20026U

static u32 semihostCall(u32 op, const void *arg)
{
    register u32 r0 __asm__("r0") = op;
    register const void *r1 __asm__("r1") = arg;

    /*
     * .align 2 because the host identifies a semihosting trap by reading back
     * the halted instruction, and a misaligned BKPT would not be where it
     * looks. memory clobber because the host reads and writes the buffers
     * these blocks point at.
     */
    __asm__ volatile (
        ".align 2 \n"
        "bkpt 0xAB \n"
        : "+r"(r0)
        : "r"(r1)
        : "memory"
    );

    return r0;
}

/*
 * The host's stdout, opened once and kept. 0 means "not tried yet" — a real
 * handle is never 0, since the spec reserves that for the host's own stdin.
 */
static int stdoutHandle = 0;

static int semihostOpenStdout(void)
{
    static const char name[] = ":tt";

    /* The length excludes the terminator, per the spec, even though the name
     * is NUL-terminated anyway. */
    const u32 block[3] = {
        (u32)(uintptr_t)name,
        OPEN_W,
        (u32)(sizeof(name) - 1U),
    };

    return (int)semihostCall(SYS_OPEN, block);
}

size_t semihostWrite(const void *data, size_t len)
{
    if (stdoutHandle == 0) {
        stdoutHandle = semihostOpenStdout();
    }

    /* -1 is the spec's failure return, and is what comes back when nothing is
     * servicing semihosting at all. Nothing is reading the output in that
     * case, so report it as dropped rather than retrying forever. */
    if (stdoutHandle < 0) {
        return 0U;
    }

    const u32 block[3] = {
        (u32)stdoutHandle,
        (u32)(uintptr_t)data,
        (u32)len,
    };

    /* SYS_WRITE returns what it could *not* write, not what it did. */
    const u32 unwritten = semihostCall(SYS_WRITE, block);

    return len - (size_t)unwritten;
}

void semihostExit(int status)
{
    /*
     * SYS_EXIT_EXTENDED (0x20), not plain SYS_EXIT (0x18): on AArch32 the
     * latter takes its reason directly in r1 and has nowhere to put an exit
     * status, so every run would look successful. The extended call takes a
     * pointer to {reason, status} and is the only form on this architecture
     * that can report a failing suite.
     */
    const u32 block[2] = {
        ADP_STOPPED_APPLICATION_EXIT,
        (u32)status,
    };

    (void)semihostCall(SYS_EXIT_EXTENDED, block);
}
