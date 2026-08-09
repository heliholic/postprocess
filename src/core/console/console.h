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

#include "core/common/core.h"
#include "core/drivers/itm/itm.h"

#ifndef CONSOLE_ITM_PORT
#define CONSOLE_ITM_PORT 0U
#endif

#ifdef __cplusplus
extern "C" {
#endif

static inline void consoleWrite(const void *buf, size_t count)
{
#if ITM_DEBUG_ENABLED
    ITM_SendBuf(CONSOLE_ITM_PORT, (const u8 *)buf, count);
#else
    UNUSED(buf);
    UNUSED(count);
#endif
}

#ifdef __cplusplus
}
#endif
