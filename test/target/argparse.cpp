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
 */

/*
 * The reading end of the .test_data area; the format, and why the argv
 * arrives this way at all, are in argparse.h. The writing end is
 * write_test_args() in test/target/target_test.py.
 */

#include <cstring>

#include "argparse.h"

/*
 * Data area for passing information from the host. The linker script reserves
 * it as NOLOAD, so the ELF carries no bytes for it and only the host's second
 * load ever puts anything there.
 */
extern char __test_data_start[];
extern char __test_data_end[];

namespace {

/* Marks the area as written rather than powered up that way. Four bytes, not
 * a word: the host writes them in this order and no endianness is involved. */
constexpr char argsMagic[] = {'A', 'R', 'G', 'S'};

} /* namespace */

int readTestArgs(const char **argv, int argvMax)
{
    const char * pos = __test_data_start;
    const char * end = __test_data_end;

    int argc = 0;

    if (std::memcmp(pos, argsMagic, sizeof(argsMagic)) == 0) {
        pos += sizeof(argsMagic);
        while (pos < end && argc < argvMax && *pos) {
            argv[argc++] = pos;
            while (pos < end && *pos++);
        }

        /* The area survives both a reload and a reset, so reset the marker. */
        std::memset(__test_data_start, 0, sizeof(argsMagic));
    }

    if (argc == 0) {
        argv[0] = "rfx_target_tests";
        argc = 1;
    }

    return argc;
}
