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

#pragma once

/// ARM semihosting, for the on-target test image only. Never for shipped
/// firmware: every call here traps to the debug host, so with nothing
/// servicing it the trap is an unhandled debug exception rather than a no-op.
///
/// Declarations only. The calls themselves live in semihosting.c, where the
/// pointer-to-register conversions the ABI needs are ordinary C casts rather
/// than something every C++ includer has to see through -Wold-style-cast.

#include "core/common/core.h"
#include "core/common/system.h"

#ifdef __cplusplus
extern "C" {
#endif

/// Write `len` bytes to the host's stdout. Returns the number delivered, which
/// is 0 when no host is servicing semihosting.
size_t semihostWrite(const void *data, size_t len);

/// End the run, handing `status` to the host as the process exit code.
///
/// Returns only when nothing is servicing semihosting; the caller is expected
/// to park rather than carry on.
void semihostExit(int status);

#ifdef __cplusplus
}
#endif
