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
 * STM32H743xI RAM-resident memory map.
 *
 * A sibling of STM32H743xI.ld, not an INCLUDE of it: for an image loaded
 * straight into AXI SRAM over SWD and run from there, never touching flash.
 * The on-target test image (test/target/) is the one image that links
 * against this today, but nothing here is specific to it — any image meant
 * to run directly from RAM takes this file the same way. SRAM is the real
 * region; FLASH and BULK both alias onto it, since sections_cm7.ld places
 * every section against those two names and neither exists as physical
 * memory here.
 *
 * FLASH and BULK are the same 512K region. ld tracks one running address per
 * underlying region, not per alias name, so sections placed against either
 * name draw from one pool, and the linker's overflow check covers that pool
 * as a whole rather than an arbitrary boundary within it.
 *
 * .itcm_code's VMA region (ITCM) is genuinely distinct from its LMA region
 * (FLASH), so the reset path still copies it out of SRAM at boot. .data's `>
 * BULK AT> FLASH` names the same region on both sides, so ld collapses its
 * load and run address to one: __data_load == __data_start, the loader
 * writes .data straight to its run address, and the reset path's copy of it
 * is a no-op over itself. Harmless, but an image linked here exercises no
 * real .data copy the way STM32H743xI.ld's does.
 *
 * ITCM and DTCM carry the same layout as STM32H743xI.ld. SRAM stands in for
 * both FLASH and BULK, and SRAM_D2 carries a heap — see below — leaving only
 * SRAM_D3 (BDMA) unused unless an image reaches for it.
 */

ENTRY(Reset_Handler)

MEMORY
{
    ITCM   (rwx) : ORIGIN = 0x00000000, LENGTH = 64K
    DTCM   (rwx) : ORIGIN = 0x20000000, LENGTH = 128K
    SRAM   (rwx) : ORIGIN = 0x24000000, LENGTH = 512K   /* AXI SRAM, D1 */
    SRAM_D2(rwx) : ORIGIN = 0x30000000, LENGTH = 288K   /* peripheral DMA */
    SRAM_D3(rwx) : ORIGIN = 0x38000000, LENGTH = 64K    /* BDMA */
}

REGION_ALIAS("FLASH",    SRAM)
REGION_ALIAS("BULK",     SRAM)
REGION_ALIAS("DMAPOOL",  SRAM_D2)
REGION_ALIAS("BDMAPOOL", SRAM_D3)

INCLUDE sections_cm7.ld

/*
 * The pools this image adds to the layout sections_cm7.ld already placed.
 * Both are region-assigned like every pool there, so the linker's own
 * overflow check covers them; no separate ASSERT needed.
 */
SECTIONS
{
    /*
     * A heap, in SRAM_D2 for now: it is otherwise unused here, so borrowing
     * it leaves the whole of BULK free for .data/.bss to grow, rather than
     * competing with them for the same pool. Shipped firmware never
     * allocates after init and its real linker script carries no heap at
     * all; an image linked here that wants one — the on-target test image
     * does, for CppUTest's own internal allocations — gets it from this
     * pool.
     *
     * SRAM_D2 is non-cacheable (SystemInit() gives it that MPU region for
     * DMA coherency), unlike BULK. Irrelevant to a plain heap's correctness,
     * only to its speed.
     */
    .heap (NOLOAD) : ALIGN(8)
    {
        __heap_start = .;
        . += 128K;
        __heap_end = .;
    } > SRAM_D2

    /*
     * A landing area for any data the debug host want to pass on.
     *
     * SRAM_D3, because a debug host can only write memory the part brings
     * up on its own: D2 SRAM comes out of reset unclocked and stays that
     * way until memoryInit() enables it, long after such a write would
     * happen, while D3 has no clock gate at all. Nothing is using the
     * region at that point either — what claims it is BDMA, which belongs
     * to firmware that has not started yet — so a reader is expected to
     * take what it needs early. SystemInit() maps it non-cacheable, so what
     * the debug port wrote and what the core reads cannot disagree.
     *
     * Outside .bss and its pools by construction, and NOLOAD so loading the
     * image does not clear it either: the write lands before Reset_Handler
     * runs and has to survive it.
     */
    .test_data (NOLOAD) : ALIGN(4)
    {
        __test_data_start = .;
        . += 4K;
        __test_data_end = .;
    } > SRAM_D3
}
