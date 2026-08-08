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
 * libg_nano/libstdc++_nano reference these but don't implement them:
 * libstdc++'s wchar_t stream-sync buffer (instantiated as soon as <iostream>
 * is linked, whether or not wide I/O is ever used) calls putwc/getwc/ungetwc,
 * and strftime()'s internal implementation shares an object file with
 * wcsftime() that calls swprintf() regardless of which entry point is
 * actually used. GoogleTest calls strftime() for its own timestamps and
 * links <iostream>; nothing in this test image performs wide-character I/O,
 * so these only need to exist, never to work — same stub philosophy as
 * core/syscalls/syscalls.c, test-only because shipped firmware links neither
 * <iostream> nor strftime().
 */

#include <wchar.h>

#include "core/common/core.h"

/* _DEFAULT_SOURCE makes wchar.h #define these to fputwc()/fgetwc(); the real
 * functions still need defining somewhere, which is what those macros assume
 * when a caller doesn't want the inlined form. */
#undef putwc
#undef getwc

wint_t putwc(wchar_t wc, FILE *stream)
{
    UNUSED(wc);
    UNUSED(stream);
    return WEOF;
}

wint_t getwc(FILE *stream)
{
    UNUSED(stream);
    return WEOF;
}

wint_t ungetwc(wint_t wc, FILE *stream)
{
    UNUSED(wc);
    UNUSED(stream);
    return WEOF;
}

int swprintf(wchar_t *restrict ws, size_t n, const wchar_t *restrict format, ...)
{
    UNUSED(ws);
    UNUSED(n);
    UNUSED(format);
    return -1;
}
