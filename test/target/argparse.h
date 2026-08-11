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

#pragma once

/// The run's argv, read out of memory rather than passed in.
///
/// A board has no command line. test/target/target_test.py stamps the
/// arguments into the image's .test_data area as a second load, before the
/// core is started: the four bytes `ARGS`, then each argument
/// NUL-terminated, then an empty one to end the list. NUL-delimited rather
/// than one line, so an argument can carry whitespace of its own.

int readTestArgs(const char **argv, int argvMax);
