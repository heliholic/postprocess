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

#if ENABLE_ITM_DEBUG

#define ITM_WriteU8(port,data)           (ITM->PORT[(port)].u8  = (data))
#define ITM_WriteU16(port,data)          (ITM->PORT[(port)].u16 = (data))
#define ITM_WriteU32(port,data)          (ITM->PORT[(port)].u32 = (data))

#ifdef __cplusplus
extern "C" {
#endif

uint8_t  ITM_SendU8(const size_t port, const uint8_t data);
uint16_t ITM_SendU16(const size_t port, const uint16_t data);
uint32_t ITM_SendU32(const size_t port, const uint32_t data);

void     ITM_SendBuf(const size_t port, const void * data, size_t len);

#ifdef __cplusplus
}
#endif

#else /* ENABLE_ITM_DEBUG */

#define ITM_WriteU8(port,data)          (data)
#define ITM_WriteU16(port,data)         (data)
#define ITM_WriteU32(port,data)         (data)

#define ITM_SendU8(port,data)           (data)
#define ITM_SendU16(port,data)          (data)
#define ITM_SendU32(port,data)          (data)

#define ITM_SendBuf(port,data,len)      ((void)0)

#endif /* ENABLE_ITM_DEBUG */
