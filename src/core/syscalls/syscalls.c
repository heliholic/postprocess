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
 * The syscall stubs newlib links against. There is no operating system
 * underneath and the firmware opens no files, so each one fails.
 *
 * Defined here so the toolchain's own are never linked: libnosys supplies the
 * same failures, most of them carrying a .gnu.warning section the linker
 * prints on every build.
 *
 * The list is what the tree actually references, not all 21 stubs libnosys
 * carries a warning for. A name that nothing links needs nothing here; one
 * that starts being linked announces itself as a fresh link warning.
 *
 * None of these set errno. Doing so would pull in newlib's reentrancy
 * structures — _impure_data and a 312-byte stdio FILE table among them — and
 * nothing in the image reads errno back.
 */

#include <stddef.h>

#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>

#include "core/common/core.h"

WEAK int _getpid(void)
{
    return -1;
}

WEAK int _kill(int pid, int sig)
{
    UNUSED(pid);
    UNUSED(sig);
    return -1;
}

WEAK void *_sbrk(ptrdiff_t increment)
{
    UNUSED(increment);
    return (void *)-1;
}

WEAK int _gettimeofday(struct timeval *tv, void *tz)
{
    UNUSED(tv);
    UNUSED(tz);
    return -1;
}

WEAK int _isatty(int fd)
{
    UNUSED(fd);
    return 0;
}

WEAK int _open(const char *path, int flags, int mode)
{
    UNUSED(path);
    UNUSED(flags);
    UNUSED(mode);
    return -1;
}

WEAK int _close(int fd)
{
    UNUSED(fd);
    return -1;
}

WEAK int _fstat(int fd, struct stat *st)
{
    UNUSED(fd);
    UNUSED(st);
    return -1;
}

WEAK off_t _lseek(int fd, off_t offset, int whence)
{
    UNUSED(fd);
    UNUSED(offset);
    UNUSED(whence);
    return -1;
}

WEAK ssize_t _read(int fd, void *buf, size_t count)
{
    UNUSED(fd);
    UNUSED(buf);
    UNUSED(count);
    return -1;
}

WEAK ssize_t _write(int fd, const void *buf, size_t count)
{
    UNUSED(fd);
    UNUSED(buf);
    UNUSED(count);
    return -1;
}

WEAK _Noreturn void _exit(int status)
{
    UNUSED(status);
    FOREVER;
}
