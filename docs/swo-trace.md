# SWO trace on STM32H743 — debugging notes

**State: SWO capture does not work on DEVEBOX.** The ITM will not drain into
the trace fabric. This file is the handoff for continuing that work: the
topology the part actually presents, a reproduction, a probe checklist with the
values to expect, what is already ruled out and how it was measured, and the
experiments left to run.

Firmware's share is `core/drivers/itm/` and `core/console/`, programmed by
`SystemInit()` under `ITM_DEBUG_ENABLED`; see
[on-target-gtest.md](on-target-gtest.md) for how the test image uses it.
Everything below the ITM belongs to the debug host, and that is where the
failure is.

## Component topology

STM32H743 does not put the asynchronous trace output at the ARMv7-M standard
`TPIU_BASE` (`0xE0040000`). The trace components sit on the system APB debug
bus behind the debug port's APB-D access port (AP2), with an ST-specific CPU
alias for some of them. The views map `0xE00Ex000` (AP2) onto `0x5C00x000`
(CPU).

| Component | AP2 | CPU alias | Identity |
|---|---|---|---|
| DBGMCU | `0xE00E1000` | `0x5C001000` | — |
| SWO | `0xE00E3000` | `0x5C003000` | `DEVID` (`+0xFC8`) = `0xEA0`, UART supported |
| SWTF (funnel) | `0xE00E4000` | `0x5C004000` | two slave ports only |
| TPIU | `0xE00F5000` | — | `DEVID` = `0xA0`, synchronous only |

**Use the `swo` object, never the `tpiu` object.** `target/stm32h7x.cfg`
creates both — `swo create ... -ap-num 2 -baseaddr 0xE00E3000` and `tpiu create
... -ap-num 2 -baseaddr 0xE00F5000` — and only the SWO accepts UART/NRZ.
Driving the other fails with `stm32h7x.tpiu does not support protocol uart`.

The SWTF implements two slave ports: writing `0x3FF` to its control register
reads back `0x303`. That is the hardware width, not a masked write.

## Reproducing

Two images are useful. The RAM test image is the documented path and has a
fixed clock; the blink firmware in flash is the better signal generator because
it writes continuously.

| Image | Clock | Traffic |
|---|---|---|
| `build/devebox-test/test/target/rfx_target_tests.elf` | 64 MHz HSI — runs before `boardInit()`, so no PLL switch | one burst: `HELLO` plus GoogleTest output, then idle |
| `build/devebox-debug/src/targets/rfx_DEVEBOX.elf` | 480 MHz, PLL1 | `blink!\r\n` every 500 ms, forever |

Start the server, then drive it over the TCL/telnet port:

```sh
cmake --preset devebox-test && cmake --build --preset devebox-test
setsid openocd -f src/targets/DEVEBOX/openocd.cfg > /tmp/oo.log 2>&1 < /dev/null &
```

`Reset_Handler` moves between builds, so read it rather than hardcoding it:

```sh
arm-none-eabi-nm build/devebox-test/test/target/rfx_target_tests.elf | grep -w Reset_Handler
```

The RAM image is loaded and entered by hand — `load_image` sets no PC, and the
reset vector still points into flash:

```
reset halt
stm32h7x.ap2 arp_examine
load_image /abs/path/rfx_target_tests.elf
reset halt
stm32h7x.ap2 mww 0xE00E3FB0 0xC5ACCE55
stm32h7x.ap2 mww 0xE00E4FB0 0xC5ACCE55
stm32h7x.ap2 mww 0xE00E4000 0x00000303
stm32h7x.swo configure -protocol uart -formatter 0 -traceclk 64000000 -pin-freq 2000000 -output /tmp/swo.out
stm32h7x.swo enable
reg pc 0x24000888
resume
```

Feed it with `cat script.txt | nc -q3 localhost 4444`. Arm capture **after** the
last reset: a reset clears the funnel and SWO configuration, and anything
emitted before capture is armed is dropped rather than buffered.

## Probe checklist

Run this against a resumed target that has already produced output. Every value
below is what the failing system reports, so a difference is progress.

```
halt
mdw 0xE0000000 1          # ITM stimulus port 0
mdw 0xE0000E80 1          # ITM_TCR
mdw 0xE0000E00 1          # ITM_TER
mdw 0xE000EDFC 1          # DEMCR
mdw 0x5C001004 1          # DBGMCU_CR (CPU alias, works when AP2 does not)
mdw 0x5C004000 1          # SWTF control
stm32h7x.ap2 mdw 0xE00E3010   # SWO ACPR
stm32h7x.ap2 mdw 0xE00E30F0   # SWO SPPR
mww 0x580244E0 0x00000003     # GPIOB clock, needed to read GPIOB at all
mdw 0x58020400 1          # GPIOB_MODER
mdw 0x58020420 1          # GPIOB_AFRL
```

| Probe | Observed | Meaning |
|---|---|---|
| stimulus port 0 | `0` | **the fault** — FIFO full, ITM cannot accept |
| `ITM_TCR` | `0x0081000D` | `BUSY` (bit 23) set; enabled and stalled |
| `ITM_TER` | `0x1` | port 0 enabled |
| `DEMCR` | `0x01000000` | `TRCENA` set |
| `DBGMCU_CR` | `0x0070003F` | `TRACECLKEN`, `D1DBGCKEN`, `D3DBGCKEN`, D1/D2 low-power debug |
| SWTF control | `0x303` | both slave ports enabled |
| SWO `ACPR` | `0x1F` | prescaler 32: 64 MHz to 2 MHz |
| SWO `SPPR` | `0x2` | UART/NRZ |
| `GPIOB_MODER` | `0xFFFFFEBF` | PB3 in alternate-function mode (reset default) |
| `GPIOB_AFRL` | `0x0` | AF0 = TRACESWO (reset default) |

**A stimulus port reading `1` proves nothing on its own.** It reads `1` after
reset because the FIFO is empty, not because it drained. Only a `1` sampled
*after* the image has written is evidence of draining. Misreading this inverts
the diagnosis and points at the cable.

## Ruled out

Each confirmed by readback on the target, not by inspection.

- **Firmware.** `SystemInit()` programs `DEMCR.TRCENA`, `ITM_LAR`, `ITM_TCR`
  (`0x0001000D`), `ITM_TPR`, `ITM_TER` as intended; verified in the
  disassembly and in the registers. Commit `3f09314`, predating the ITM driver
  and the header-only console, fails identically — build it in a worktree to
  re-confirm. The refactor after it is not implicated.
- **SWO, funnel, DBGMCU, DEMCR, pin.** All as tabulated above. Additionally
  setting the D3 low-power debug bits (bits 6-8, `DBGMCU_CR` = `0x007001FF`)
  changes nothing, though the SWO and SWTF sit in D3.
- **The pin drives.** Switch PB3 to a GPIO output (`GPIOB_MODER` =
  `0xFFFFFE7F`) and `GPIOB_IDR` bit 3 follows writes to `BSRR` (`0x58020418`,
  `0x8` to set, `0x80000` to clear). GPIOB's clock is off by default; enabling
  it changes nothing about SWO.
- **Adapter.** STLINK-V3 `V3J15M7B5S1`, carrying `STLINK_F_HAS_TRACE`. OpenOCD
  arms it and it stays armed across a run rather than being torn down — confirm
  with `-d3` and `grep "Tracing:" /tmp/oo.log`, which should show `recording at
  2000000Hz` with no following `disable`.
- **Rate and framing.** `-traceclk` at 64, 120, 200, 240, 480 MHz and
  `-formatter` 0 and 1 all yield zero bytes. A wrong trace clock produces
  misframed bytes, not silence.
- **The wire.** Not implicated, and not testable this way: with the ATB stalled
  at the ITM nothing is transmitted for a cable to carry. Bit-banging PB3 as a
  GPIO to test the link is inconclusive — at ~500 Hz over USB the receiver sees
  break conditions rather than frames, and discards them. Lowering `-pin-freq`
  to 10 kHz to make hand-toggled frames plausible is the only version of that
  test worth running.

## Next

In order.

1. **Find what gates the trace ATB clock.** This is the open question. The
   components' APB side is clocked — every register is writable and reads back
   — while the ATB will not accept data. `TRACECLKEN` is set. Settle it against
   RM0433's trace clock tree; the SVD at
   [`src/debug/svd/stm32h743.svd`](../src/debug/svd/stm32h743.svd) names only
   `TRACECLKEN` and is not enough on its own.
2. **Try Cortex-Debug.** It drives SWO through its own `swoConfig` rather than
   these commands, so it separates chip state from something specific to
   driving OpenOCD directly. `.vscode/launch.json` is already configured.
3. **Try a different OpenOCD.** The installed binary is the STMicroelectronics
   fork, `0.12.0-00033-g0de861e21`; a source tree sits at
   `~/Projects/STM32/OpenOCD`. Whether the working configuration this
   originally had used a different build is unestablished.
4. **Settle [`debug/swo/cortex-m7.init`](../src/debug/swo/cortex-m7.init).**
   Its `$TPI_BASE` writes target `0xE0040000`, which the topology table shows
   is not this part's asynchronous trace block, so on STM32H743 they are inert.
   Unresolved on STM32F722, where `TPI_BASE` is real hardware — which alone
   does not establish the script does anything Cortex-Debug would not.

## Traps

- **AP2 examination fails intermittently**, and near-silently:
  `Warn : target stm32h7x.ap2 examination failed`. Every trace component hangs
  off AP2, and `stm32h7x.cfg` reaches DBGMCU through it, so `cpu0`'s
  `examine-end` handler aborts at its first access and leaves `TRACECLKEN` and
  the funnel slave ports unapplied. Nothing reports a trace-specific fault:
  `swo configure`/`swo enable` still succeed and capture is simply empty. The
  state survives an OpenOCD restart and a USB reset of the probe. Recover with
  `stm32h7x.ap2 arp_examine`; that does **not** re-run `examine-end`, which is
  `stm32h7x.cpu0 arp_examine`. Check for the warning in the log before trusting
  any capture result.
- **`pkill -f openocd` kills the shell issuing it**, because the pattern matches
  that shell's own command line. Use `pkill -x openocd`.
- **`swo configure` is rejected while capture is enabled** —
  `Cannot configure TPIU/SWO; stm32h7x.swo is enabled!`. Issue `stm32h7x.swo
  disable` first, or the run silently keeps the previous settings.
- **A wedged AP2 cascades**: once one `stm32h7x.ap2` access fails, subsequent
  reads report the *first* failing address regardless of what was asked for.
  Re-examine before believing a dump.
