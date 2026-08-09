# SWO trace on STM32H743

Technical note on the trace path behind `core/console/`: the clock it depends
on, the CoreSight components it runs through, how to capture it, and how to
diagnose it when it carries nothing.

Firmware's share is `core/drivers/itm/` and `core/console/`, programmed by
`SystemInit()` under `ITM_DEBUG_ENABLED`. Everything below the ITM belongs to
the debug host. [on-target-gtest.md](on-target-gtest.md) covers the on-target
test image that consumes it.

## The trace clock is pll1_r

**`pll1_r` clocks the CoreSight trace fabric once sys_ck runs from `pll1_p`.**
With `RCC_PLLCFGR.DIVR1EN` clear the fabric has no clock: the ITM accepts
writes until its stimulus FIFO fills, then stalls with `ITM_TCR.BUSY` set
permanently, and nothing reaches SWO or the pin.

The failure inspects as healthy. The trace components' APB side is clocked by
`D1DBGCKEN`/`D3DBGCKEN`, independently of the fabric, so every configuration
register accepts writes and reads back correctly while carrying nothing.

`systemPreInit()` enables `DIVR1EN` alongside `DIVP1EN` and `DIVQ1EN`. **The
debug host cannot supply this**: the `DIVxEN` bits are ignored once PLL1 is on,
and PLL1 is running and feeding sys_ck before any debugger attaches, so a write
to `RCC_PLLCFGR` at that point reads back with the bit still clear.

`PLL1_R` is 2 against a 960 MHz VCO, making `pll1_r` 480 MHz, which is what
`-traceclk` takes. It is not gated behind `ITM_DEBUG_ENABLED`: accessing trace
registers with the trace clock stopped can hang the core and drop the debugger,
so a release image that left it off would be hostile to anyone attaching to it,
against the cost of one PLL output divider.

The clock tree in `system_stm32h743xx.c` is otherwise unaffected — `pll1_r`
feeds nothing else, and enabling an output divider does not disturb the VCO.

## Component topology

STM32H743 does not put the asynchronous trace output at the ARMv7-M standard
`TPIU_BASE` (`0xE0040000`), which on this part reads back as zeros from the CPU.
The trace components sit on the system APB debug bus behind the debug port's
APB-D access port (AP2), with an ST-specific CPU alias for some of them. The
views map `0xE00Ex000` (AP2) onto `0x5C00x000` (CPU).

| Component | AP2 | CPU alias | Identity |
|---|---|---|---|
| DBGMCU | `0xE00E1000` | `0x5C001000` | — |
| SWO | `0xE00E3000` | `0x5C003000` | `DEVID` (`+0xFC8`) = `0xEA0`, UART supported |
| SWTF (funnel) | `0xE00E4000` | `0x5C004000` | two slave ports only |
| TPIU | `0xE00F5000` | — | `DEVID` = `0xA0`, synchronous only |

**The SWO is the asynchronous output; the TPIU is not.**
`target/stm32h7x.cfg` creates an object for each — `swo create ... -ap-num 2
-baseaddr 0xE00E3000` and `tpiu create ... -ap-num 2 -baseaddr 0xE00F5000` —
and only the SWO accepts UART/NRZ. Driving the other fails with
`stm32h7x.tpiu does not support protocol uart`.

The SWTF implements two slave ports. Writing `0x3FF` to its control register
reads back `0x303`; that is the hardware width, not a masked write.

DEVEBOX's `openocd.cfg` selects the native ST-Link driver
(`interface/stlink-dap.cfg`, `dapdirect_swd`) rather than `hla_swd`. `hla_swd`
creates no DAP, and `stm32h7x.cfg` guards the whole trace block with
`if {![using_hla]}`, so under it no `swo`/`tpiu` object exists to arm.

## Capture

Load the RAM image and enter it by hand — `load_image` sets no PC, and the
reset vector still points into flash. `Reset_Handler` moves between builds, so
read it with `arm-none-eabi-nm` rather than hardcoding it.

```
reset halt
load_image <abs path>/rfx_target_tests.elf
reset halt
stm32h7x.ap2 mww 0xE00E3FB0 0xC5ACCE55        # unlock SWO's CoreSight LAR
stm32h7x.ap2 mww 0xE00E4FB0 0xC5ACCE55        # unlock SWTF's CoreSight LAR
stm32h7x.ap2 mww 0xE00E4000 0x00000303        # enable the funnel's slave ports
stm32h7x.swo configure -protocol uart -formatter 0 \
    -traceclk 480000000 -pin-freq 2000000 -output <file>
stm32h7x.swo enable
reg pc <Reset_Handler>
resume
```

**Arm capture after the last reset and before `resume`.** A reset clears the
funnel and SWO configuration, and anything emitted before capture is armed is
dropped rather than buffered.

`-traceclk` is the trace clock, 480 MHz; `-pin-freq` is the wire's baud, and
takes `RFX_SWO_HZ` (2 MHz). The two are independent.

PB3 needs no firmware setup: it is in alternate-function mode with AF0 selected
at reset (`GPIOB_MODER` `0xFFFFFEBF`, `GPIOB_AFRL` `0x0`), and GPIOB's
peripheral clock is not required for the trace output. That clock *is* required
to read those registers back, which otherwise return an unrelated latched value.

## Packet framing

The capture holds raw ITM packets, not bytes. A one-byte write to stimulus
port 0 is a `0x01` header followed by the datum, so `bl` appears as
`01 62 01 6c`. Recover the text with:

```sh
python3 -c "
import sys
d=open('<file>','rb').read()
o=bytearray(); i=0
while i < len(d)-1:
    if d[i]==0x01: o.append(d[i+1]); i+=2
    else: i+=1
sys.stdout.write(o.decode('ascii','replace'))"
```

## Diagnosis

Sample a resumed target that has already produced output.

| Probe | Address | Carrying data | Stalled |
|---|---|---|---|
| ITM stimulus port 0 | `0xE0000000` | `1`, can accept | `0`, FIFO full |
| `ITM_TCR` | `0xE0000E80` | `0x0001000D` | `0x0081000D`, `BUSY` set |
| `RCC_PLLCFGR` | `0x5802442C` | `0x00070008`, `DIVR1EN` set | `0x00030008` |
| `DBGMCU_CR` | `0x5C001004` | `0x0070003F` | same |
| SWTF control | `0x5C004000` | `0x303` | same |
| SWO `ACPR` / `SPPR` | `0xE00E3010` / `0xE00E30F0` (AP2) | `0x1F` / `0x2` | same |

Only the first three discriminate. `DBGMCU_CR` reads through the CPU alias when
AP2 does not, which makes it the reliable check that `TRACECLKEN`,
`D1DBGCKEN` and `D3DBGCKEN` are set.

**The stimulus port reads `1` whenever the FIFO is empty**, which immediately
after reset is indistinguishable from a FIFO that drained. Sample it only after
the image has written, or the reading inverts the diagnosis.

**A stalled ITM excludes the wire.** With the fabric unclocked nothing is
transmitted, so a cable or pin fault cannot be distinguished from a clock fault
downstream of the stall and is not the place to look first. Equally, a wrong
`-traceclk` yields misframed bytes rather than silence: an empty capture is a
clock or fabric fault, not a baud mismatch.

## Failure modes

- **AP2 examination fails intermittently**, and near-silently:
  `Warn : target stm32h7x.ap2 examination failed`. Every trace component hangs
  off AP2, and `stm32h7x.cfg` reaches DBGMCU through it, so `cpu0`'s
  `examine-end` handler aborts at its first access and leaves `TRACECLKEN` and
  the funnel slave ports unapplied. Nothing reports a trace-specific fault —
  `swo configure` and `swo enable` still succeed, and the capture is simply
  empty. The state survives an OpenOCD restart and a USB reset of the probe.
  Recover with `stm32h7x.ap2 arp_examine`, which does **not** re-run
  `examine-end`; that is `stm32h7x.cpu0 arp_examine`. Check the log for the
  warning before trusting an empty capture.
- **A wedged AP2 cascades.** Once one `stm32h7x.ap2` access fails, subsequent
  reads report the first failing address regardless of what was asked for.
  Re-examine before believing a dump.
- **`swo configure` is rejected while capture is enabled** —
  `Cannot configure TPIU/SWO; stm32h7x.swo is enabled!` — and the previous
  settings stay in force. Issue `stm32h7x.swo disable` first.

## Open

- **Whether [`debug/swo/cortex-m7.init`](../src/debug/swo/cortex-m7.init) is
  needed on either part.** Its `$TPI_BASE` writes target `0xE0040000`, which
  the topology table shows is not this part's asynchronous trace block, so on
  STM32H743 they are inert. Unresolved on STM32F722, where `TPI_BASE` is real
  hardware — which alone does not establish the script does anything
  Cortex-Debug's built-in handling would not.
- **STM32H723.** `system_stm32h723xx.c` configures PLL1 the same way and leaves
  `DIVR1EN` clear, so the same stall is expected there. Unconfirmed on hardware.
- **Cortex-Debug.** It drives SWO through its own `swoConfig` rather than these
  commands, and needs its own confirmation.
