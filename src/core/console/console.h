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

#include <stddef.h>

/// SWO console write path: ITM stimulus port 0.
///
/// ITM is programmed by SystemInit() when ITM_DEBUG_ENABLED is set, so output
/// also works headless — with no VSCode/Cortex-Debug session attached, only
/// something capturing the SWO wire. TPIU stays with the host debugger.
///
/// Always compiled into a board build, but not called from any firmware
/// main() yet: today's only caller is test/target/main.cpp. Whether shipped
/// firmware should also run a console is a separate decision this does not
/// make.
///
/// C linkage at file scope, so callers may be either language.

#ifdef __cplusplus
extern "C" {
#endif

/// Write count bytes to the console. Never blocks: SWO is a lossy,
/// best-effort link, and a byte that cannot be written within a bounded
/// number of tries — no probe attached, or nothing capturing SWO, so the
/// ITM FIFO never drains — is dropped rather than waited for. No-ops when
/// ITM is not enabled (builds without ITM_DEBUG_ENABLED).
void consoleWrite(const void *buf, size_t count);

#ifdef __cplusplus
}
#endif
