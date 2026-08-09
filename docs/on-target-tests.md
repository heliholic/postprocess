# On-target tests

Running the unit test suite on real hardware instead of the host, with ARM
semihosting carrying the report and the exit status, wrapped so it behaves
like a normal host test binary from the command line: build, run, see live
output, get a pass/fail exit code. Working notes; nothing here is settled
until it is recorded as decided, same convention as
[architecture.md](architecture.md).

The code is in [test/target/](../test/target/), the on-target linker script in
[core/platform/linker/STM32H743xI-ram.ld](../src/core/platform/linker/STM32H743xI-ram.ld),
the CMake helper in
[cmake/RFXTargetTests.cmake](../cmake/RFXTargetTests.cmake). Configure and
build and run with:

```
cmake --preset devebox-test
cmake --build --preset devebox-test
ctest --preset devebox-test
```

The board must be attached on its debug probe. `ctest` loads the image, runs
it, prints the report and reports pass/fail like any host test.

## Decided

- **CppUTest, on the host as well as on target.** The on-target image is
  size-bound: `FLASH` and `BULK` share one 512K pool (see below), and the
  framework is most of what goes in it. CppUTest formats through its own
  `SimpleString` and `printf`, which costs 71,740 B of text for a one-test
  image, 13.69% of the region.
  GoogleTest — the obvious alternative — reports through `<iostream>`, and
  linking `<iostream>` at all instantiates libstdc++'s locale machinery
  whether a test touches it or not; `time_get`, `money_get`, `ctype_w`,
  `_strtod_l` and `__strftime` then outweigh both the framework's own logic
  and the code under test, at 219,208 B and 84% for the same one test. One
  framework covers both suites rather than two, because the curated-subset
  plan (see Open) compiles the *same* `test/unit/*.cpp` sources into both
  binaries, which needs one set of macros.
- **Pinned to a CppUTest commit, not to v4.0.** v4.0 (2022) declares
  `cmake_minimum_required(VERSION 3.1)`, pushes its own `CFLAGS`/`CXXFLAGS`
  into the consuming build, and builds its own test suite and examples
  unconditionally — all of which reach a `FetchContent` consumer. Post-4.0
  master is `PROJECT_IS_TOP_LEVEL`-aware, exports namespaced
  `CppUTest::CppUTest` targets, and touches no global flags. No tagged release
  carries that yet, so the pin is a commit SHA.
- **CppUTest's include directories are marked `SYSTEM`.** Its headers use
  C-style casts throughout, and its assertion macros expand into the
  *including* translation unit — so `-Wold-style-cast` fires on our own test
  sources, and at `RFX_WERROR` that is an error. Third-party code is never
  held to this project's warning settings (`RFXWarnings.cmake`); marking the
  includes `SYSTEM` is how that rule reaches a warning carried in by a macro.
  Via `INTERFACE_SYSTEM_INCLUDE_DIRECTORIES` rather than the `SYSTEM` target
  property, which needs CMake 3.25 while this project requires 3.24.
- **CppUTest's platform probes are pre-answered for the target build.**
  `check_cxx_symbol_exists()` skips a probe whose result variable is already
  cached, which is the supported seam for saying "not on this platform".
  Necessary because the toolchain file sets
  `CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY` — the cross-compiler cannot
  produce a runnable host executable — so probes never link, and a symbol
  newlib merely *declares* reads back as present. `CPPUTEST_HAVE_FORK`/`KILL`/
  `WAITPID` back run-each-test-in-its-own-process, meaningless on a
  single-core image with no OS; `CPPUTEST_HAVE_GETTIMEOFDAY` is genuinely
  absent, so CppUTest reports 0 ms per test rather than garbage.
  `CMAKE_HAVE_PTHREADS_CREATE`/`CMAKE_HAVE_PTHREAD_CREATE` are the same
  problem one level down: CppUTest runs `find_package(Threads)`, which probes
  by linking, so *every* library name it tries reads as present, it settles on
  the first (`pthreads`), and the image then fails to link with `cannot find
  -lpthreads`.
- **`CPPUTEST_STD_CPP_LIB_DISABLED` is left off, tempting as it looks for a
  freestanding image.** It makes CppUTest define `new` as a macro before
  libstdc++'s own headers see it, at which point `<type_traits>` — which
  `core/common/core.h` needs — stops compiling. What it would save is small
  regardless: with it on, the C++ library CppUTest pulls in is `<new>` and
  `<string>`, not `<iostream>`, and `<iostream>` was the whole problem.
- **One test tree, and a test is COMMON unless it cannot be.** Both binaries
  draw from `test/unit/`, whose files cover a feature rather than a source
  file — there is no correspondence to `src/` to keep up. `rfx_test_sources()` in
  `test/CMakeLists.txt` takes `COMMON` plus whichever of `HOST` and `TARGET`
  the binary being built can run. `HOST` is for a test needing something only
  a hosted environment has — a filesystem, real threads, host-sized memory —
  or whose subject is a host-side fake; `TARGET` is for one whose subject is
  the silicon. A source named with no category ahead of it fails the
  configure, because a test that is never compiled reads exactly like one that
  passes.

  Whether a test *can* be `COMMON` is decided by whether the hardware it
  touches sits behind a seam — a fake on the host, the real driver on target —
  not by this list.

  Compiling the whole tree into the image is affordable, which is what settles
  the default. Measured on DEVEBOX: **797 B of text per test**, against 439 KB
  free in the shared 512K pool, so roughly 560 more tests fit. Run time is ~3.2 s of
  fixed cost (connect, load) plus ~0.05 s per test quiet. The per-test `-v`
  line costs ~0.3 s over semihosting, an order more than the test itself —
  worth dropping once the suite is large.
- **`test/target/` holds the image and no tests at all.** The entry point, the
  heap and the semihosting channel; every test the image runs comes from
  `test/unit/`, one tree for the whole suite. `boot_test.cpp` lives there like
  the rest, under `TARGET`: its subject is the image on silicon — that it
  reached `main()` and can report a result — so it is what fails when the
  harness is broken rather than the code under test.
- **`CPPUTEST_EXTENSIONS` (the mocking library) is built for the host only.**
  `CppUTestExt`'s `MockSupport` is what replaces gmock. Nothing in the target
  image links it today, so a target build does not build it at all.
- **The image runs from RAM, never from flash.** Every run loads straight into
  AXI SRAM over SWD and jumps there directly — no erase/program cycle, no
  flash wear, and each iteration is a memory write rather than a flash
  algorithm run. This works with zero changes to shared startup code, not
  because of any special-casing: `SystemInit()` already points `SCB->VTOR` at
  `g_pfnVectors`, a linker symbol, not a hardcoded flash address (see
  [startup.md](startup.md)); `Reset_Handler`'s first instruction sets its own
  SP from `__main_stack_end`, another linker symbol; and
  `sections_cm7.ld` places every section against a region literally *named*
  `FLASH`, never a hardcoded address. `STM32H743xI-ram.ld` is a sibling of
  `STM32H743xI.ld` — same pattern every `<mcu>.ld` already follows, generic to
  any image run straight from RAM rather than specific to this test image —
  that aliases `FLASH` and `BULK` onto AXI SRAM instead of real flash and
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
- **`FLASH` and `BULK` alias onto the whole of AXI SRAM**, not a fixed split
  of it: `ld` tracks one running address per underlying region, not per alias
  name, so code, rodata and `.data`/`.bss` all draw from one 512K pool, and
  the linker only reports an overflow when the image genuinely does not fit —
  not because of an arbitrary boundary drawn in advance.
- **The heap lives in `SRAM_D2`, not `BULK`.** CppUTest allocates internally —
  every `SimpleString` it builds while reporting — and its leak detector wraps
  `malloc`/`new` besides; shipped firmware never allocates after init and its
  real linker script carries no heap at all, so this exists only in the test
  image. `SRAM_D2` is otherwise unused here (zero DMA pools in this image), so
  borrowing it leaves the whole of `BULK` free for `.data`/`.bss` to grow
  instead of competing with the heap for the same pool. `SRAM_D2` is non-cacheable
  (`SystemInit()`'s MPU region, for DMA coherency) — irrelevant to a plain
  heap's correctness, only its speed, and the framework's own allocations are
  too small and infrequent to care. `test/target/syscalls.c` is a bump
  allocator between the linker symbols `__heap_start`/`__heap_end`, and the
  same file's `_write()` is the semihosting override below.
- **`_sbrk`/`_write` in `src/core/syscalls/syscalls.c` are
  `__attribute__((weak))`.** Zero behavior change for every existing build —
  nothing else defines them yet. `rfx_core` is `INTERFACE`, so that file
  compiles directly into every consumer rather than linking as a separate
  object; without `weak`, the test image's own `_sbrk()`/`_write()` would be
  a duplicate-symbol error, not a clean override. Shipped firmware's stubs
  always fail; the test image's overrides in `test/target/syscalls.c` are
  the seams those stubs otherwise lack.
- **No POSIX feature-test macro, and no wide-character stubs.** The image
  needs neither: CppUTest reaches for nothing that `-std=c++20`'s
  `__STRICT_ANSI__` hides from newlib, and links no `<iostream>`, so
  libstdc++'s wide-char stream-sync buffer — which references
  `putwc`/`getwc`/`ungetwc`/`swprintf` that libstdc++_nano does not implement
  — is never instantiated.
- **Full upstream CppUTest, not a shim.** The freestanding constraints in
  [architecture.md](architecture.md) — no exceptions, no RTTI, no heap after
  init — are a shipped-firmware policy, not a hard toolchain limit; the test
  image is a separate artifact, never flown, and can carry a heap and (if it
  ever proves necessary) exceptions/RTTI purely for its own build.
  `-fno-exceptions -fno-rtti` are left in place regardless: CppUTest degrades
  to return-based fatal assertions without them, so plain upstream CppUTest
  links and runs with no toolchain-flag changes.
- **`rfx_add_target_tests()` is a sibling of `rfx_add_firmware()`, not a
  parameterization of it.** They diverge in nearly every post-build step —
  the test image links `rfx::helios` + `CppUTest::CppUTest`, never
  `rfx::main`; skips `check_no_double.cmake` (the framework's own internals
  use `double` for reasons unrelated to the code under test); and emits no
  `.hex`/`.bin`/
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
- **The image reports for itself over ARM semihosting, on one channel.**
  `_write()` (`test/target/syscalls.c`) issues `SYS_WRITE` to the host's own
  stdout, so CppUTest's report arrives on OpenOCD's stdout, which is what
  `ctest` captures. The run then ends with `SYS_EXIT_EXTENDED` carrying
  CppUTest's failure count (`test/target/semihosting.c`). `SYS_EXIT_EXTENDED`
  (0x20) and not plain `SYS_EXIT` (0x18): on AArch32 the latter takes its
  reason directly in r1 with nowhere to put a status, so every run would look
  successful. Report and verdict travelling the same channel, in order, is
  what makes a single process the whole test run. Semihosting halts the core
  on every write, which for a few KB of report is not worth optimising.
- **OpenOCD's own exit status is the suite's result**, so nothing has to parse
  a log to find the verdict: OpenOCD services `SYS_EXIT_EXTENDED` by exiting
  with the status it was handed. Confirmed against the installed OpenOCD
  0.12.0 (STMicroelectronics fork) — `semihostExit(7)` gives `openocd` exit
  code 7.
- **`cmake/target-test.cmake`, run with `cmake -P`, drives the run** — the
  same script-mode pattern as `cmake/flash-dfu.cmake`, and no GDB. OpenOCD
  alone can reset, load, arm semihosting, set the PC and resume. The script
  exists
  for the two things a bare `add_test()` cannot do: read the entry point out
  of the ELF header (see below), and tell a failing suite apart from a run
  that never happened — a suite with one failing test and an OpenOCD that
  never reached the board both exit 1, so the verdict comes from CppUTest's
  own closing line in the captured output and the exit status only decides
  whether to look for it.
- **The PC comes from the ELF header's entry point, masked.** `reset halt`
  leaves the core at whatever is in flash; the RAM image is reached by
  pointing the PC at its entry. Taken from the header rather than named in the
  script, so it follows `ENTRY()` in the linker script. Bit 0 of that address
  is the Thumb bit, not part of the address — on Cortex-M the instruction set
  lives in the xPSR T bit, so the raw ELF entry (`0x…7d`) would set a
  misaligned PC and must be masked to `0x…7c`.
- **One `add_test()` for the whole run, not one per `TEST()`.** Enumerating
  cases the way `cpputest_discover_tests()` does means running the binary to
  ask it, which here is a full load-and-run on the board — and the answer
  would be a list `ctest` could only re-run the same way, one board round trip
  each. `RUN_SERIAL`, since one probe is driven exclusively from reset to
  exit, and a `TIMEOUT`, since an image that faults before reaching
  `semihostExit()` never hands OpenOCD a status to exit with.
- **The `ctest` entry is registered only when OpenOCD is found.** A machine
  that can build for the board may not have one attached; without OpenOCD the
  image still configures and builds, and there is simply no test to run.
### SWO

The test image does not use SWO — semihosting carries its report, as above.
What follows is the trace path an interactive debug session uses, kept here
because it is the same board and the same probe, and because the findings cost
a lot to establish.

- **ITM is programmed by `SystemInit()` when `ENABLE_ITM_DEBUG` is 1
  (defined on `rfx::common` in `src/CMakeLists.txt` for every build alike,
  following `RFX_DEBUG` so release images leave the trace hardware off); the
  path out is write-only via the ITM driver (`core/modules/itm/`). TPIU is the
  host debug tooling's job, on every board, not firmware's.** In short:
  a caller reaches `ITM_SendBuf()`, which pushes bytes into ITM's stimulus
  port 0 (`ITM->PORT[0]`) — real, CPU-writable, ARMv7-M-standard ground. TPIU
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
  anything else in this section. Only DEVEBOX needed the change; every other
  target works fine either way for plain flash/debug, and for the on-target
  test run, which needs no trace capture at all.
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
- **`ITM_SendBuf()` waits for the stimulus port rather than dropping.** Its
  inner loop spins while `ITM->PORT[port].u32` reads 0, so a session that
  enables trace without draining it stalls the caller once the FIFO fills.
  The outer guard (`ITM->TCR` and `ITM->TER`) means an unattached board emits
  nothing and never spins.

## Verification

Both suites run end to end, on this machine with a DEVEBOX (STM32H743) on an
ST-Link V3.

`ctest --preset host-test` — six cases, registered and passing individually.

`ctest --preset devebox-test` — the image loads into RAM, runs, and passes in
about 3 s:

```
1/1 Test #1: rfx_target_tests .................   Passed    3.23 sec
```

Three paths were exercised deliberately:

- **Pass.** Exit status 0 all the way from `RunAllTests()` through
  `SYS_EXIT_EXTENDED` to OpenOCD's exit code to `ctest`.
- **Failure.** A deliberately failing `TEST()`, added under `test/unit/` as a
  throwaway probe and removed once this was confirmed (nothing named
  `spike_test.cpp` is part of the tree), gives `ctest` a failure and puts
  CppUTest's full diagnostic — file, line, expected and actual — in the
  captured output:
  ```
  test/unit/spike_test.cpp:36: error: Failure in TEST(Spike, DeliberateFailure)
	  LONGS_EQUAL(42, 7) failed
	  expected <42 (0x2a)>
	  but was  < 7 (0x7)>
  Errors (1 failures, 2 tests, 2 ran, 2 checks, 0 ignored, 0 filtered out, 0 ms)
  ...
  1 on-target test(s) failed
  ```
- **No board.** OpenOCD failing to reach a target reports the run as not having
  happened, rather than as a test failure.

A build host with no OpenOCD on `PATH` configures and builds the image and
registers no `ctest` entry, with a status line saying so.

Image size:

```
SRAM:    75152 B / 512 KB  14.33%
DTCM:     4104 B / 128 KB   3.13%
SRAM_D2:   128 KB / 288 KB  44.44%   (the heap)
```

One `SRAM` line, not separate `FLASH`/`SRAM` ones: `--print-memory-usage`
reports against the region's real name, and `FLASH`/`BULK` are aliases onto
the same 512K pool (see above) — confirmed by reproducing the same
`REGION_ALIAS`/`AT>` pattern against upstream `ld` directly. 75152 B is
71740 B of text plus 3412 B of `.data`/`.bss`.

Two link warnings remain, both benign and both about facilities CppUTest
reaches for and this image does not provide: `_gettimeofday is not
implemented` (its per-test timing, so every test reports 0 ms) and `_open is
not implemented` (its JUnit XML output path, which nothing here enables).
`--gc-sections` may drop either; the warning is emitted before that runs.

To drive a run by hand — to break somewhere, or to inspect state at the end:

```
cmake --preset devebox-test && cmake --build --preset devebox-test
openocd -f src/targets/DEVEBOX/openocd.cfg &
arm-none-eabi-gdb build/devebox-test/test/target/rfx_target_tests.elf
```

In GDB:

```
target extended-remote :3333
monitor reset halt
monitor arm semihosting enable
load
set $pc = &Reset_Handler
continue
```

## Open

Mapped, not built.

- **Tests with a real subject.** The tree covers `core/common/core.h` and
  `core/modules/version/version.h` and nothing else, and carries no `HOST` test at all.
  The categories are exercised rather than merely written, but the coverage
  they classify is thin.
- **A seam for hardware.** No fake exists under `test/mocks/`, so no test yet
  faces the question the `COMMON` default rests on: what a driver test stands
  on when the host has no registers.
- **RTOS-dependent tests.** The current image runs before `chSysInit()`,
  matching today's host tests exactly — no threading, no scheduler decisions
  compounding whatever risk is still open elsewhere. A second on-target entry
  point that calls `rtosStart()` first and runs from a ChibiOS thread, for
  tests that need `chThdCreateStatic`/`chThdSleep`/mutexes exercised for
  real, is materially harder (a semihosting write halts the core, so one from
  a test thread stops every other thread with it; and the exit call needs a
  safe context) and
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
