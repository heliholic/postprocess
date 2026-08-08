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
 * STM32H743xI on-target test memory map.
 *
 * A sibling of STM32H743xI.ld, not an INCLUDE of it: the image never touches
 * flash. It is loaded straight into AXI SRAM over SWD and run from there, so
 * FLASH here aliases the first half of AXI SRAM instead of real flash at
 * 0x08000000. sections_cm7.ld places every section against a region named
 * FLASH, never a hardcoded address, so nothing else about the shared section
 * layout changes.
 *
 * AXI SRAM is split in two: the first half stands in for FLASH (code,
 * rodata, and the load-address copies mem_copy pulls .data/FAST_CODE out of),
 * the second half is BULK as usual (ordinary .data/.bss). The split is a
 * starting point, not a measured budget: the linker reports a region
 * overflow by name if either half is too small once real code lands here.
 *
 * ITCM and DTCM are untouched: only the flash/SRAM split changes for a
 * RAM-resident image. SRAM_D2 carries the heap — see below — leaving only
 * SRAM_D3 (BDMA) genuinely unused by this image.
 */

ENTRY(Reset_Handler)

MEMORY
{
    FLASH  (rx)  : ORIGIN = 0x24000000, LENGTH = 256K
    ITCM   (rwx) : ORIGIN = 0x00000000, LENGTH = 64K
    DTCM   (rwx) : ORIGIN = 0x20000000, LENGTH = 128K
    SRAM   (rwx) : ORIGIN = 0x24040000, LENGTH = 256K   /* AXI SRAM, D1, second half */
    SRAM_D2(rwx) : ORIGIN = 0x30000000, LENGTH = 288K   /* peripheral DMA */
    SRAM_D3(rwx) : ORIGIN = 0x38000000, LENGTH = 64K    /* BDMA */
}

REGION_ALIAS("BULK",     SRAM)
REGION_ALIAS("DMAPOOL",  SRAM_D2)
REGION_ALIAS("BDMAPOOL", SRAM_D3)

INCLUDE sections_cm7.ld

/*
 * A heap, in SRAM_D2 for now: it is otherwise unused by this image, so
 * borrowing it leaves BULK free for .data/.bss to grow as real tests land,
 * rather than competing with them for the same 256K. GoogleTest allocates
 * internally and is not written for a freestanding environment; shipped
 * firmware never allocates after init and its real linker script carries no
 * heap at all — this exists only here.
 *
 * SRAM_D2 is non-cacheable (SystemInit() gives it that MPU region for DMA
 * coherency), unlike BULK. Irrelevant to a plain heap's correctness, only to
 * its speed, and GoogleTest's own allocations are small and infrequent
 * enough not to care.
 *
 * Region-assigned like every other pool in sections_cm7.ld, so the linker's
 * own overflow check covers it; no separate ASSERT needed.
 */
SECTIONS
{
    .heap (NOLOAD) : ALIGN(8)
    {
        __heap_start = .;
        . += 128K;
        __heap_end = .;
    } > SRAM_D2
}
