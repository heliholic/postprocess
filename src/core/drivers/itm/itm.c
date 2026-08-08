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

#include "core/common/system.h"
#include "core/drivers/itm/itm.h"

#if ITM_DEBUG_ENABLED

void __ITM_Send(const size_t port, const u8 * data, size_t len)
{
    if ((ITM->TCR & BIT(0)) && (ITM->TER & BIT(port)))
    {
        for (size_t i = 0; i < len; i++) {
            uint retries = ITM_SEND_RETRIES;

            while (ITM->PORT[port].u32 == 0U) {
                if (--retries == 0U) return;
            }

            ITM->PORT[port].u8 = data[i];
        }
    }
}

uint8_t __ITM_SendU8(const size_t port, const uint8_t data)
{
#if NONBLOCKING_ITM_ENABLED
    if (ITM->PORT[port].u32 != 0UL)
    {
#else
    if ((ITM->TCR & BIT(0)) && (ITM->TER & BIT(port)))
    {
        while (ITM->PORT[port].u32 == 0UL) __NOP();
#endif
        ITM->PORT[port].u8 = data;
    }
    return data;
}

uint16_t __ITM_SendU16(const size_t port, const uint16_t data)
{
#if NONBLOCKING_ITM_ENABLED
    if (ITM->PORT[port].u32 != 0UL)
    {
#else
    if ((ITM->TCR & BIT(0)) && (ITM->TER & BIT(port)))
    {
        while (ITM->PORT[port].u32 == 0UL) __NOP();
#endif
        ITM->PORT[port].u16 = data;
    }
    return data;
}

uint32_t __ITM_SendU32(const size_t port, const uint32_t data)
{
#if NONBLOCKING_ITM_ENABLED
    if (ITM->PORT[port].u32 != 0UL)
    {
#else
    if ((ITM->TCR & BIT(0)) && (ITM->TER & BIT(port)))
    {
        while (ITM->PORT[port].u32 == 0UL) __NOP();
#endif
        ITM->PORT[port].u32 = data;
    }
    return data;
}

#endif /* ITM_DEBUG_ENABLED */

