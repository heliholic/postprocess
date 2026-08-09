# SWO trace on STM32H7

Technical note on getting SWO/ITM output off an STM32H7. The part needs more
explicit setup than simpler STM32 families: the trace fabric has its own clock
that only firmware can start, and the trace components are neither at the
ARMv7-M standard addresses nor reachable from the CPU's own bus.

Addresses below are for parts carrying the SW trace funnel — RM0433
(STM32H742/743/750/753) and RM0399 (STM32H745/747/755/757), both `DEV_ID`
`0x450`. RM0455 (`0x480`) and RM0468 (`0x483`) have no funnel and differ.

## The trace clock is pll1_r

**`pll1_r` clocks the CoreSight trace fabric once sys_ck runs from `pll1_p`.**
With `RCC_PLLCFGR.DIVR1EN` (bit 18) clear the fabric has no clock: the ITM
accepts writes until its stimulus FIFO fills, then stalls with `ITM_TCR.BUSY`
set permanently, and nothing reaches the SWO or the pin.

The failure inspects as healthy. The trace components' APB side is clocked by
`DBGMCU_CR.D1DBGCKEN`/`D3DBGCKEN`, independently of the fabric, so ITM, funnel
and SWO configuration registers all accept writes and read back correct while
carrying nothing. Only the ITM's stall bits distinguish the two cases.

**Firmware must enable `DIVR1EN`, and must do it before PLL1 is switched on.**
The `DIVxEN` bits are latched while the PLL is running: a write to
`RCC_PLLCFGR` with PLL1 on is silently discarded, reading back with the bit
still clear. Since PLL1 is up and feeding sys_ck long before any debugger
attaches, no debug host can supply this — including tooling that otherwise
configures SWO for itself, such as Cortex-Debug, CubeIDE's SWV or J-Link.
Enabling it at PLL setup costs one output divider and does not disturb the VCO.

`-traceclk` (or the debugger's equivalent "core clock" field) takes `pll1_r`'s
frequency, which is the VCO divided by `R1 + 1` — 480 MHz for a 960 MHz VCO
with R=2. It is not necessarily sys_ck, though a configuration deriving both
from the same VCO with `P == R` makes them equal.

Leaving the trace clock stopped in shipped images is its own hazard: accessing
trace registers while the fabric is unclocked is a known cause of core hangs and
dropped debug connections on this family, which makes such an image hostile to
anyone attaching to it.

## Component topology

STM32H7 does not put the asynchronous trace output at the ARMv7-M standard
`TPIU_BASE` (`0xE0040000`); that block reads back as zeros from the CPU. The
trace components sit on the system APB debug bus (APB-D), reachable through the
debug port's access port 2, with an ST-specific CPU alias for some of them. The
views map `0xE00Ex000` (AP2) onto `0x5C00x000` (CPU).

| Component | AP2 | CPU alias | Identity |
|---|---|---|---|
| DBGMCU | `0xE00E1000` | `0x5C001000` | — |
| SWO | `0xE00E3000` | `0x5C003000` | `DEVID` (`+0xFC8`) = `0xEA0`, UART supported |
| SWTF (funnel) | `0xE00E4000` | `0x5C004000` | two slave ports |
| TPIU | `0xE00F5000` | — | `DEVID` = `0xA0`, synchronous only |

**The SWO is the asynchronous output; the TPIU is not.** The TPIU at
`0xE00F5000` serves synchronous parallel trace and rejects UART/NRZ. OpenOCD's
`target/stm32h7x.cfg` creates an object for each — `swo create ... -ap-num 2
-baseaddr 0xE00E3000` and `tpiu create ... -ap-num 2 -baseaddr 0xE00F5000` — and
driving the wrong one fails with `does not support protocol uart`.

Both the SWO and the SWTF carry a CoreSight lock register at the usual `+0xFB0`
offset, and discard configuration writes until unlocked with `0xC5ACCE55`.

The SWTF implements two slave ports. Writing `0x3FF` to its control register
reads back `0x303`; that is the hardware width, not a masked write. Its slave
ports must be enabled for ITM traffic to reach the SWO.

`DBGMCU_CR` must have `TRACECLKEN`, `D1DBGCKEN` and `D3DBGCKEN` set. Debugger
configurations generally do this themselves; it is worth confirming, because
nothing downstream reports its absence.

The trace pin is PB3, which needs no firmware setup: it is in alternate-function
mode with AF0 selected at reset (`GPIOB_MODER` `0xFFFFFEBF`, `GPIOB_AFRL` `0x0`),
and GPIOB's peripheral clock is not required for the trace output. That clock
*is* required to read those registers back, which otherwise return an unrelated
latched value and invite a false diagnosis.

## Capture with OpenOCD

The probe driver matters: the legacy `hla_swd` transport creates no DAP, and
`stm32h7x.cfg` guards its whole trace block with `if {![using_hla]}`, so under
it no `swo` or `tpiu` object exists to arm. Use the native driver
(`interface/stlink-dap.cfg` with `transport select dapdirect_swd`) or an
equivalent.

```
stm32h7x.ap2 mww 0xE00E3FB0 0xC5ACCE55        # unlock SWO's CoreSight LAR
stm32h7x.ap2 mww 0xE00E4FB0 0xC5ACCE55        # unlock SWTF's CoreSight LAR
stm32h7x.ap2 mww 0xE00E4000 0x00000303        # enable the funnel's slave ports
stm32h7x.swo configure -protocol uart -formatter 0 \
    -traceclk 480000000 -pin-freq 2000000 -output <file>
stm32h7x.swo enable
```

A GDB session gets the same effect through `monitor` on each line.

**Arm capture after the last reset and before resuming.** A reset clears the
funnel and SWO configuration, and anything emitted before capture is armed is
dropped rather than buffered.

`-traceclk` is the trace clock feeding the SWO's prescaler; `-pin-freq` is the
resulting baud on the wire. The two are independent, and the probe samples at
`-pin-freq` regardless of what the chip was actually programmed to emit.

## Packet framing

The capture holds raw ITM packets, not bytes. A one-byte write to stimulus
port 0 is a `0x01` header followed by the datum, so `bl` appears as
`01 62 01 6c`. Wider writes and other ports use different headers, and
timestamp and synchronisation packets are interleaved. Recovering the text of a
single-port byte stream:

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
| `ITM_TCR` | `0xE0000E80` | `BUSY` (bit 23) clear | `BUSY` set |
| `RCC_PLLCFGR` | `0x5802442C` | `DIVR1EN` (bit 18) set | clear |
| `DBGMCU_CR` | `0x5C001004` | `TRACECLKEN`, `D1DBGCKEN`, `D3DBGCKEN` set | same |
| SWTF control | `0x5C004000` | slave ports enabled | same |
| SWO `ACPR` / `SPPR` | `0xE00E3010` / `0xE00E30F0` (AP2) | prescaler, `0x2` for UART | same |

Only the first three discriminate; the rest read identically whether or not the
fabric is clocked. `DBGMCU_CR` reads through the CPU alias when AP2 does not,
which makes it the dependable check on the debug clocks.

**The stimulus port reads `1` whenever the FIFO is empty**, which immediately
after reset is indistinguishable from a FIFO that drained. Sample it only after
the image has written, or the reading inverts the diagnosis.

**A stalled ITM excludes the wire.** With the fabric unclocked nothing is
transmitted, so a cable or pin fault cannot be distinguished from the stall and
is not the place to look first. Equally, a wrong trace clock yields misframed
bytes rather than silence: an empty capture points at the clock or the fabric,
a garbled one at the baud.

## Failure modes

- **AP2 examination fails intermittently**, and near-silently:
  `Warn : target stm32h7x.ap2 examination failed`. Every trace component hangs
  off AP2, and `stm32h7x.cfg` reaches DBGMCU through it, so the `examine-end`
  handler on the CPU target aborts at its first access and leaves `TRACECLKEN`
  and the funnel slave ports unapplied. Nothing reports a trace-specific fault —
  `swo configure` and `swo enable` still succeed, and the capture is simply
  empty. The state survives an OpenOCD restart and a USB reset of the probe.
  Recover with `<target>.ap2 arp_examine`, which does **not** re-run
  `examine-end`; that is `<target>.cpu0 arp_examine`. Check the log for the
  warning before trusting an empty capture.
- **A wedged AP2 cascades.** Once one AP2 access fails, subsequent reads report
  the first failing address regardless of what was asked for. Re-examine before
  believing a dump.
- **`swo configure` is rejected while capture is enabled** —
  `Cannot configure TPIU/SWO; ... is enabled!` — and the previous settings stay
  in force, so a run can silently use the wrong trace clock. Disable first.
- **Debug-port writes and CPU writes are not equivalent** for this address
  range. A write issued over SWD to the trace block can succeed where the
  identical store executed by the CPU faults, so a value confirmed by readback
  through the debugger does not establish that firmware could have written it.
