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

#ifndef ITM_DEBUG_ENABLED
#define ITM_DEBUG_ENABLED 0
#endif

#ifndef FAST_ITM_SEND_ENABLED
#define FAST_ITM_SEND_ENABLED 0
#endif

#ifndef NONBLOCKING_ITM_ENABLED
#define NONBLOCKING_ITM_ENABLED 0
#endif

#if ITM_DEBUG_ENABLED

#ifndef ITM_SEND_RETRIES
#define ITM_SEND_RETRIES  1000U
#endif

#if FAST_ITM_SEND_ENABLED
# define ITM_SendU8(port,data)           (ITM->PORT[(port)].u8  = (data))
# define ITM_SendU16(port,data)          (ITM->PORT[(port)].u16 = (data))
# define ITM_SendU32(port,data)          (ITM->PORT[(port)].u32 = (data))
#else
# define ITM_SendU8(port,data)           __ITM_SendU8((port),(data))
# define ITM_SendU16(port,data)          __ITM_SendU16((port),(data))
# define ITM_SendU32(port,data)          __ITM_SendU32((port),(data))

#ifdef __cplusplus
extern "C" {
#endif

void __ITM_Send(const size_t port, const u8 * data, size_t len);

uint8_t  __ITM_SendU8(const size_t port, const uint8_t data);
uint16_t __ITM_SendU16(const size_t port, const uint16_t data);
uint32_t __ITM_SendU32(const size_t port, const uint32_t data);

#ifdef __cplusplus
}
#endif

#endif /* FAST_ITM_SEND_ENABLED */

#endif /* ITM_DEBUG_ENABLED */
