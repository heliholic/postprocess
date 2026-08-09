# On-target GoogleTest

Running the unit test suite on real hardware instead of the host, with SWO
standing in for stdout/stderr, wrapped so it behaves like a normal host test
binary from the command line: build, run, see live output, get a pass/fail
exit code. Working notes; nothing here is settled until it is recorded as
decided, same convention as [architecture.md](architecture.md).

The code is in [test/target/](../test/target/), the on-target linker script in
[core/platform/linker/STM32H743xI-test.ld](../src/core/platform/linker/STM32H743xI-test.ld),
the CMake helper in
[cmake/RFXTargetTests.cmake](../cmake/RFXTargetTests.cmake). Configure and
build with `cmake --preset devebox-test && cmake --build --preset
devebox-test`; there is no `ctest` integration yet (see Open).

## Decided

- **The image runs from RAM, never from flash.** Every run loads straight into
  AXI SRAM over SWD and jumps there directly — no erase/program cycle, no
  flash wear, and each iteration is a memory write rather than a flash
  algorithm run. This works with zero changes to shared startup code, not
  because of any special-casing: `SystemInit()` already points `SCB->VTOR` at
  `g_pfnVectors`, a linker symbol, not a hardcoded flash address (see
  [startup.md](startup.md)); `Reset_Handler`'s first instruction sets its own
  SP from `__main_stack_end`, another linker symbol; and
  `sections_cm7.ld` places every section against a region literally *named*
  `FLASH`, never a hardcoded address. `STM32H743xI-test.ld` is a sibling of
  `STM32H743xI.ld` — same pattern every `<mcu>.ld` already follows — that
  redefines where `FLASH` physically sits (the first half of AXI SRAM) and
  changes nothing else.
- **`reset halt` before every `load`.** AXI SRAM is cached, and writing fresh
  code into it over the debug port bypasses the CPU's I-cache — a stale line
  from a previous run could otherwise survive into the next one. A core reset
  disables the caches; `SystemInit()` re-enables them later in the same boot
  sequence, with a fresh invalidate as part of enabling them. Sequence:
  `monitor reset halt` → `load` → `set $pc = &Reset_Handler` → `continue`.
  Explicit `set $pc`, not relied on from `load`: `Reset_Handler` sets its own
  SP as its first instruction and `SystemInit()` repoints `VTOR`, so nothing
  else needs priming by hand.
- **AXI SRAM is split in two**: the first half stands in for `FLASH` (code,
  rodata, and the load-address copies `mem_copy` pulls `.data`/`FAST_CODE` out
  of), the second half is `BULK` as usual (ordinary `.data`/`.bss`). A
  starting point, not a measured budget — the linker reports a region
  overflow by name if either half is too small once more tests land.
- **The heap lives in `SRAM_D2`, not `BULK`.** GoogleTest allocates
  internally and is not written for a freestanding environment; shipped
  firmware never allocates after init and its real linker script carries no
  heap at all — this exists only in the test image. `SRAM_D2` is otherwise
  unused here (zero DMA pools in this image), so borrowing it leaves `BULK`
  free for `.data`/`.bss` to grow instead of competing with the heap for the
  same 256K. `SRAM_D2` is non-cacheable (`SystemInit()`'s MPU region, for DMA
  coherency) — irrelevant to a plain heap's correctness, only its speed, and
  GoogleTest's own allocations are too small and infrequent to care.
  `test/target/_sbrk.c` is a bump allocator between the linker symbols
  `__heap_start`/`__heap_end`.
- **`_sbrk`/`_write` in `syscalls.c` are `__attribute__((weak))`.** Zero
  behavior change for every existing build — nothing else defines them yet.
  `rfx_core` is `INTERFACE`, so `syscalls.c` compiles directly into every
  consumer rather than linking as a separate object; without `weak`, the test
  image's own `_sbrk()` would be a duplicate-symbol error, not a clean
  override. Also exactly the seam `_write()`'s own `/* TODO: route to the
  debug console once one exists. */` comment already asks for.
- **`GTEST_HAS_FILE_SYSTEM=0`.** GoogleTest's own documented switch for a
  target with no filesystem (`gtest-port.h`), disabling its temp-file/XML
  report/most stream-redirection paths. Does not, on its own, remove every
  POSIX dependency — see next.
- **`_DEFAULT_SOURCE`.** `fileno()`/`fdopen()` are wrapped by GoogleTest
  unconditionally, `GTEST_HAS_FILE_SYSTEM` or not ("must always be
  available... to detect if a pipe points to a terminal", per
  `gtest-port.h`). `-std=c++20` (not `gnu++20`) defines `__STRICT_ANSI__`,
  which newlib's `sys/features.h` reads as "hide anything past strict ISO C"
  unless a POSIX feature-test macro says otherwise; `_DEFAULT_SOURCE` is that
  macro, and restores `fileno`/`fdopen`'s declarations.
- **`test/target/wide_stdio_stubs.c` stubs `putwc`/`getwc`/`ungetwc`/
  `swprintf`.** `libg_nano`/`libstdc++_nano` reference these but don't
  implement them: libstdc++'s wide-`char` stream-sync buffer is instantiated
  as soon as `<iostream>` is linked, whether or not wide I/O is ever used, and
  `strftime()`'s internal implementation shares an object file with
  `wcsftime()` that calls `swprintf()` regardless of which entry point is
  actually used. GoogleTest calls `strftime()` for its own timestamps and
  links `<iostream>`; nothing in this test image performs wide-character I/O,
  so these only need to exist, never to work. `getwc`/`putwc` are `#define`d
  to `fgetwc`/`fputwc` once `_DEFAULT_SOURCE` is set, so the stub file
  `#undef`s both before defining the real symbols.
- **Full upstream GoogleTest, not a shim.** The freestanding constraints in
  [architecture.md](architecture.md) — no exceptions, no RTTI, no heap after
  init — are a shipped-firmware policy, not a hard toolchain limit; the test
  image is a separate artifact, never flown, and can carry a heap and (if it
  ever proves necessary) exceptions/RTTI purely for its own build.
  `-fno-exceptions -fno-rtti` are left in place regardless: GoogleTest
  auto-detects `__EXCEPTIONS`/`__GXX_RTTI` and degrades gracefully
  (return-based fatal assertions, no `typeid`) without them, so plain
  upstream GoogleTest links and runs with no toolchain-flag changes.
- **`rfx_add_target_tests()` is a sibling of `rfx_add_firmware()`, not a
  parameterization of it.** They diverge in nearly every post-build step —
  the test image links `rfx::helios` + `GTest::gtest`, never `rfx::main`;
  skips `check_no_double.cmake` (GoogleTest's own internals use `double` for
  reasons unrelated to the code under test); and emits no `.hex`/`.bin`/
  `flash` target, since it is loaded straight into RAM and never flashed.
  Grafting a parameter onto `rfx_add_firmware()` to suppress most of what it
  does would be more surgery on a stable, shipping function than a short
  sibling in `cmake/RFXTargetTests.cmake`.
- **`RFX_BUILD_TARGET_TESTS` is a separate option from `RFX_BUILD_TESTS`,**
  not an overload of it, guarded symmetrically in `RFXOptions.cmake`
  (`RFX_BUILD_TESTS` needs `RFX_TARGET` empty; `RFX_BUILD_TARGET_TESTS` needs
  it set). Keeps "host test" and "on-target test" conceptually and
  mechanically separate rather than overloading one option's existing
  meaning.
- **ITM is programmed by `SystemInit()` when `ITM_DEBUG_ENABLED` is set
  (defined in `RFXBoard.cmake` for every board alike, gated behind
  `RFX_DEBUG` so release images leave the trace hardware off); the SWO
  console (`core/console/`) is write-only via the ITM driver. TPIU is the
  host debug tooling's job, on every board, not firmware's.** In short:
  firmware runs `_write()` through
  `consoleWrite()`, which pushes bytes into ITM's stimulus port 0
  (`ITM->PORT[0]`) — real, CPU-writable, ARMv7-M-standard ground. TPIU
  (protocol/baud, i.e. what actually gets a byte out the physical pin) is
  deliberately left to whatever debug session is driving the board, the
  same way an interactive Cortex-Debug session already relies on OpenOCD's
  own `target/stm32h7x.cfg` to do it. This isn't a shortcut: on STM32H743
  (RM0433), which sits behind an SWO Trace Funnel, it's the *only* thing
  that works. The CPU's own bus doesn't reach
  the per-core TPIU at the standard `TPIU_BASE` (`0xE0040000`) at all — every
  register there, including the fixed, nonzero-by-definition `DEVID`
  identity register, reads back `0` from the CPU, while the same offset
  read through the external debug port's APB-D access port (AP2) returns a
  real, populated block. The funnel and the real SWO output *are*
  CPU-visible, at ST addresses no CMSIS header names (`DBGMCU_CR` at
  `0x5C001004`, the funnel's own control register at `0x5C004000`) — but a
  debug-port write to those addresses over SWD sticks (read back correctly
  through AP2) while the identical write issued as a genuine CPU store
  instruction HardFaults. A debug probe's memory access and the CPU's own
  bus are evidently not the same path for this address range on this part,
  confirmed by testing both, not assumed from either alone.
- **DEVEBOX's `openocd.cfg` uses the native ST-Link driver
  (`interface/stlink-dap.cfg`, `transport select dapdirect_swd`), not the
  legacy `hla_swd` every other target still uses.** `hla_swd` never creates
  a DAP, so `target/stm32h7x.cfg`'s own guard
  (`if {![using_hla]} { swo create ...; tpiu create ...}`) skips creating
  the `tpiu`/`swo` trace-capture objects entirely — with `hla_swd` there is
  no `tpiu`/`swo` command to arm SWO capture with, full stop, regardless of
  anything else in this section. Only DEVEBOX needed the change since it's
  the only target with on-target tests today; every other target still
  works fine either way for plain flash/debug.
- **The capture sequence, armed before `resume`** (a GDB session gets the same
  effect via `monitor` for each `stm32h7x.*` line). The component addresses
  behind these lines, and the trace clock they depend on, are in
  [swo-trace.md](swo-trace.md):
  ```
  stm32h7x.ap2 mww 0xE00E3FB0 0xC5ACCE55        # unlock SWO's CoreSight LAR
  stm32h7x.ap2 mww 0xE00E4FB0 0xC5ACCE55        # unlock SWTF's CoreSight LAR
  stm32h7x.ap2 mww 0xE00E4000 0x00000303        # enable the funnel's slave ports
  stm32h7x.swo configure -protocol uart -formatter 0 \
      -traceclk 480000000 -pin-freq 2000000 -output <file>
  stm32h7x.swo enable
  ```
  `-traceclk 480000000`, matching `sysClockHz()`: the reset path brings the
  clock tree up in `systemPreInit()`, long before `main()`, so the image runs
  at 480 MHz from PLL1 whether or not it ever reaches `boardInit()`. Confirmed
  by reading `RCC->CR` and `RCC->CFGR` back during a run — `PLL1ON` and
  `PLL1RDY` set, `SWS` reads PLL1. `RFX_SWO_HZ` (2 MHz) is unrelated; that is
  the wire's own baud, and it is what `-pin-freq` carries.
- **The trace clock is `pll1_r`, and the firmware must enable it.** See
  [swo-trace.md](swo-trace.md): with `DIVR1EN` clear the CoreSight fabric has
  no clock and nothing reaches SWO, which is not recoverable from the debug
  host.
- **Output survives from the first byte.** `consoleWrite("HELLO\n", 6)`, a
  single 6-byte burst issued before GoogleTest produces anything, arrives
  intact.

## Verification

No `ctest` integration yet (see Open) — checked by hand:

```
cmake --preset devebox-test && cmake --build --preset devebox-test
openocd -f src/targets/DEVEBOX/openocd.cfg &
arm-none-eabi-gdb build/devebox-test/test/target/rfx_target_tests.elf
```

In GDB:

```
target extended-remote :3333
monitor reset halt
load
set $pc = &Reset_Handler
break test/target/main.cpp:38
continue
print result
```

`result == 0` is confirmed on DEVEBOX (STM32H743, ST-Link V3) as of the
initial spike: one `TEST(Spike, Trivial)`, `FLASH`-alias 84% used, `BULK`
under 3%, heap region 44% used, no HardFault.

The run is also confirmed end to end over SWO, the whole GoogleTest report
arriving on the wire rather than being read out of a variable — the recipe in
[swo-trace.md](swo-trace.md), against `stm32h7x.swo` rather than GDB. Two
defects the streamed output makes visible, neither of them SWO's:

- **Every reported duration is negative** (`-7298867666786 ms`). `_gettimeofday`
  is unimplemented in this image and the link warns as much; GoogleTest reads
  it for its own timings.
- **`testing::InitGoogleTest()` is never called.** `test/target/main.cpp` goes
  straight to `RUN_ALL_TESTS()`, and GoogleTest prints its own notice saying
  the omission will eventually be enforced.

## Open

Mapped, not built. Each depends on the one before it working first.

- **Completion/exit-code signal via ARM semihosting `SYS_EXIT`**, not a
  bespoke ITM protocol. OpenOCD services semihosting without a GDB session
  attached, and it's a one-shot event at the very end of a run — unlike the
  console, which is a continuous stream better left on the fast hardware trace
  port. Needs confirming against the installed OpenOCD 0.12.0
  (STMicroelectronics fork) build.
- **`ctest` integration.** `gtest_discover_tests()` can't work cross-compiled
  — it runs the built binary on the configuring host to enumerate cases —
  so the on-target suite would register as one coarse `add_test()` per run,
  not per-`TEST()`; per-case detail stays in the streamed console text. A
  **curated subset** of `test/unit/*.cpp`, shared by relative path into the
  target binary, not a full mirror of the host suite: only one physical debug
  probe is attached, so on-target runs are inherently serialized, and tests
  that need real hardware/RTOS timing are the ones that belong here, not
  everything host already covers.
- **A Python host-side wrapper** (`tools/target-test.py`, a deliberate break
  from this repo's bash-script convention — the job is concurrent
  process/stream handling, a poor fit for bash). Flashes nothing; drives
  `reset halt` + `load` + `set $pc` the same way the manual verification above
  does, arms SWO capture *before* resuming the core with the sequence in
  Decided above (anything emitted before capture is armed is dropped, not
  buffered, per `consoleWrite()`'s own bounded-retry-then-drop), streams
  output live, watches for the semihosting exit, and translates it to a
  process exit code.
- **RTOS-dependent tests.** The current image runs before `chSysInit()`,
  matching today's host tests exactly — no threading, no scheduler decisions
  compounding whatever risk is still open elsewhere. A second on-target entry
  point that calls `rtosStart()` first and runs from a ChibiOS thread, for
  tests that need `chThdCreateStatic`/`chThdSleep`/mutexes exercised for
  real, is materially harder (concurrent SWO writes from a test thread vs.
  whatever else is running, safe context for the semihosting exit call) and
  deserves its own design pass once the bare model has real coverage on top
  of it.
- **CI.** No CI exists in this repo at all today, and on-target testing can't
  run on generic hosted runners regardless — it needs the board and probe
  physically attached. A self-hosted runner is a separate infrastructure
  decision.
- **STM32H723's trace clock.** `system_stm32h723xx.c` configures PLL1 the same
  way `system_stm32h743xx.c` did and leaves `DIVR1EN` clear, so the same ITM
  stall is expected there — see [swo-trace.md](swo-trace.md). Unconfirmed: the
  only board on a probe today is DEVEBOX, an H743. The F7 boards are unaffected,
  having neither `pll1_r` nor the trace funnel.
- **Cortex-Debug over SWO.** Not exercised since the trace clock was enabled.
  It configures SWO through its own `swoConfig` rather than the sequence above,
  but depends on the same firmware-supplied clock, so it should now work; the
  `.vscode/launch.json` configuration is already in place.
- **Whether [`debug/swo/cortex-m7.init`](../src/debug/swo/cortex-m7.init)'s
  `$TPI_BASE` writes are needed at all, on either chip.** Not part of this
  document's own build chain — it's the *interactive* Cortex-Debug path,
  `preLaunchCommands` in `launch.json` — but the same SWO ground, and the
  question fell out of finding the console's chip-specific TPIU story above.
  Cortex-Debug's own built-in SWO handling (`swoConfig` + `servertype:
  openocd`) may already issue equivalent `monitor tpiu config`-style commands
  on its own, independently of whatever `preLaunchCommands` also runs — in
  which case this script is redundant everywhere, not just on STM32H743.
  What's actually confirmed: on STM32H743, `$TPI_BASE`'s writes are inert —
  `set *addr = value` against a halted target goes through the debug port's
  AP0, the exact path this session found dead at that address (DEVID reads
  back `0` via AP0, a real value only via AP2 — see the SWO console entry
  above). Not established either way on STM32F722: `TPI_BASE` is real
  hardware there, so the writes land somewhere, but that alone doesn't prove
  Cortex-Debug's own handling isn't already doing the same configuration
  independently, making the script redundant rather than necessary. Settling
  it needs an F722 board: don't source the script for one launch and see
  whether SWO still works through Cortex-Debug's built-in handling alone.
