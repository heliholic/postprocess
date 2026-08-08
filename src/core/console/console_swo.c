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
 * Write path for ITM stimulus port 0. ITM itself is programmed in
 * SystemInit() when ITM_DEBUG_ENABLED is set. TPIU is deliberately not touched
 * here, on any board: the on-target test setup always drives this image
 * from a host debugger anyway (load/reset/resume over SWD — see
 * docs/on-target-gtest.md), and that same session's OpenOCD config
 * already programs TPIU for every target, the same way it does for an
 * interactive Cortex-Debug session today. Firmware duplicating that
 * would be redundant at best; on STM32H743 (RM0433), which sits behind
 * an SWO Trace Funnel, it is actively wrong. On that part the CPU's own
 * bus does not reach the per-core TPIU at the ARMv7-M-standard TPIU_BASE
 * (0xE0040000) at all — every register there, including the fixed,
 * nonzero-by-definition DEVID identity register, reads back 0 from the
 * CPU, while the same offset read through the external debug port's
 * APB-D access port returns a real, populated block (confirmed on
 * DEVEBOX). The funnel and the real SWO output *are* reachable at
 * CPU-visible ST addresses undocumented in any CMSIS header — but a
 * debug probe's memory access and the CPU's own bus turned out not to
 * be the same path for that address range on this part: a debug-port
 * write over SWD sticks, read back correctly through APB-D, while the
 * identical write issued as a genuine CPU store instruction HardFaults.
 * Given that, TPIU configuration for every board is left entirely to
 * the host tooling, not split per-MCU here.
 *
 * Port 0 only: the graph ports (16-23) an interactive debug session might
 * also enable belong to that session's launch config, not to firmware.
 * DWT_CTRL is left untouched for the same reason — it configures the
 * cycle-counter/comparator sampling those ports carry, not the console.
 */

#include "core/common/core.h"
#include "core/common/system.h"
#include "core/console/console.h"

#define CONSOLE_ITM_PORT 0U

/* Bounded retry per byte: the FIFO drains only if something is actually
 * capturing SWO. Without that, ITM->PORT[n].u32 never reads nonzero again,
 * and spinning on it would hang the image waiting for a listener that may
 * never attach. The count is arbitrary headroom, not a measured budget. */
#define CONSOLE_WRITE_RETRIES 1000U

void consoleWrite(const void *buf, size_t count)
{
    if ((ITM->TCR & ITM_TCR_ITMENA_Msk) && (ITM->TER & BIT(CONSOLE_ITM_PORT))) {
        const u8 * p = buf;
        for (size_t i = 0; i < count; i++) {
            unsigned int retries = CONSOLE_WRITE_RETRIES;

            while (ITM->PORT[CONSOLE_ITM_PORT].u32 == 0U) {
                if (--retries == 0U) return;
            }

            ITM->PORT[CONSOLE_ITM_PORT].u8 = p[i];
        }
    }
}
