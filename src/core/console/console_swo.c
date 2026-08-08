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
 * Programs the ITM/CoreDebug registers this console needs. TPIU is
 * deliberately not touched here, on any board: the on-target test setup
 * always drives this image from a host debugger anyway (load/reset/resume
 * over SWD — see docs/on-target-gtest.md), and that same session's OpenOCD
 * config already programs TPIU for every target, the same way it does for
 * an interactive Cortex-Debug session today. Firmware duplicating that
 * would be redundant at best; on STM32H743 (RM0433), which sits behind an
 * SWO Trace Funnel, it is actively wrong. On that part the CPU's own bus
 * does not reach the per-core TPIU at the ARMv7-M-standard TPIU_BASE
 * (0xE0040000) at all — every register there, including the fixed,
 * nonzero-by-definition DEVID identity register, reads back 0 from the
 * CPU, while the same offset read through the external debug port's
 * APB-D access port returns a real, populated block (confirmed on
 * DEVEBOX). The funnel and the real SWO output *are* reachable at
 * CPU-visible ST addresses undocumented in any CMSIS header — but a debug
 * probe's memory access and the CPU's own bus turned out not to be the
 * same path for that address range on this part: a debug-port write over
 * SWD sticks, read back correctly through APB-D, while the identical
 * write issued as a genuine CPU store instruction HardFaults. Given that,
 * TPIU configuration for every board is left entirely to the host
 * tooling, not split per-MCU here.
 *
 * What's left is real ARMv7-M-standard, always CPU-writable ground:
 *
 *   - ITM->TCR's SWOENA bit (ITM_TCR_SWOENA_Msk) is absent from 0x1000D,
 *     despite that literal being the standard "enable SWO" incantation
 *     across the wider embedded community. Without it, ITM_TCR reads back
 *     correctly but nothing reaches the pin.
 *   - ITM has its own CoreSight lock register at the standard offset
 *     (0xFB0) — CMSIS's ITM_Type doesn't name it, leaving it inside a
 *     RESERVED range. Every write to ITM's config registers is silently
 *     discarded until unlocked with the same key.
 *
 * Port 0 only: the graph ports (16-23) an interactive debug session might
 * also enable belong to that session's launch config, not to firmware.
 * DWT_CTRL is left untouched for the same reason — it configures the
 * cycle-counter/comparator sampling those ports carry, not the console.
 */

#include "core/common/system.h"
#include "core/console/console.h"

/* CoreSight Lock Access Register unlock key. Same constant on every
 * ARMv7-M/ARMv8-M part; ARM's, not this MCU's, so CMSIS carries no macro
 * for it. ITM's LAR uses the same offset (0xFB0) and the same key every
 * other CoreSight component with a LAR does. */
#define CONSOLE_LAR_UNLOCK 0xC5ACCE55U

#define CONSOLE_ITM_TCR  0x0001000DU /* cortex-m7.init's exact value */
#define CONSOLE_ITM_PORT 0U

/* Bounded retry per byte: the FIFO drains only if something is actually
 * capturing SWO. Without that, ITM->PORT[n].u32 never reads nonzero again,
 * and spinning on it would hang the image waiting for a listener that may
 * never attach. The count is arbitrary headroom, not a measured budget. */
#define CONSOLE_WRITE_RETRIES 1000U

void consoleInit(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;

    ITM->LAR = CONSOLE_LAR_UNLOCK;
    ITM->TCR = CONSOLE_ITM_TCR;
    ITM->TPR = 0xFU; /* stimulus ports 0-31 need privileged access; firmware always runs privileged */
    ITM->TER = 1U << CONSOLE_ITM_PORT;
}

void consoleWrite(const void *buf, size_t count)
{
    const unsigned char *p = (const unsigned char *)buf;

    if (!(ITM->TCR & ITM_TCR_ITMENA_Msk) || !(ITM->TER & (1U << CONSOLE_ITM_PORT))) {
        return;
    }

    for (size_t i = 0; i < count; i++) {
        unsigned int retries = CONSOLE_WRITE_RETRIES;

        while (ITM->PORT[CONSOLE_ITM_PORT].u32 == 0U) {
            if (--retries == 0U) {
                return;
            }
        }

        ITM->PORT[CONSOLE_ITM_PORT].u8 = p[i];
    }
}
