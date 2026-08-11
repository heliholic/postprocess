# On-target tests

Running the unit test suite on real hardware instead of the host, with the
arguments written into the image's memory before it starts, SWO/ITM carrying
both the report and the run's own account of itself, wrapped so it behaves
like a normal host test binary from the command line:
build, run with the flags you would give the host binary, see live output, get
a pass/fail exit code. Working notes; nothing here is settled until it is
recorded as decided, same convention as [architecture.md](architecture.md).

The code is in [test/target/](../test/target/), the on-target linker script in
[core/platform/linker/STM32H743xI-ram.ld](../src/core/platform/linker/STM32H743xI-ram.ld),
the CMake helper in
[cmake/RFXTargetTests.cmake](../cmake/RFXTargetTests.cmake), and the ctest
driver in [test/target/target_test.py](../test/target/target_test.py). Configure and
build and run with:

```
cmake --preset devebox-test
cmake --build --preset devebox-test
ctest --preset devebox-test
```

The board must be attached on its debug probe. `ctest` loads the image, runs
it, prints the report and reports pass/fail like any host test.

The build also leaves a runnable stand-in for the image beside it, taking
CppUTest's own flags — which is what `ctest` runs, and what to reach for when
narrowing to one group:

```
build/devebox-test/test/target/rfx_target_tests -v -g Math
```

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
  free in the shared 512K pool, so roughly 560 more tests fit. Run time is
  ~1.4 s of fixed cost (connect, load, SWO arm), everything on SWO.
- **`test/target/` holds the image and no tests at all.** The entry point, the
  heap, the ITM stdout/stderr path, the `.test_data` area its argv is read from and the
  event channel that carries the verdict; every test the image runs comes from
  `test/unit/`, one tree for the whole suite.
  `boot_test.cpp` lives there like the rest, under `TARGET`: its subject is
  the image on silicon — that it reached `main()` and can report a result —
  so it is what fails when the harness is broken rather than the code under
  test.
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
  same file's `_write()` is the ITM override below.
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
- **Everything travels on SWO/ITM, and semihosting is not enabled at all.**
  `_write()` (`test/target/syscalls.c`) pushes bytes to ITM stimulus port 0
  (stdout) or 1 (stderr). `test/target/target_test.py` arms SWO capture, decodes
  the raw ITM stream and writes those ports to the process's own stdout and
  stderr, which is what `ctest` captures. Beside that text, on port 15, the run
  emits structured records — run started, test started, failure, test ended,
  the tally, and the verdict (`test/target/events.h`). The last of them is what
  ends the run.

  `RUN` is emitted before the runner has looked at its arguments, not from
  CppUTest's `printTestsStarted()` hook, so that every run ending in `EXT` has
  one in front of it — a run whose arguments the runner refuses ends without
  ever starting a suite. That ordering is what lets the wrapper discard an
  `EXT` with no `RUN` before it as stray bytes rather than read it as a
  verdict. Emitting `RUN` from the hook instead cost a rejected argument its
  45-second timeout before this was moved.

  Semihosting did this job first, with a single `SYS_EXIT_EXTENDED` that
  OpenOCD serviced by exiting with the status. It worked, and it cost more than
  it looked. The exit reached OpenOCD over SWD while the report was still in
  flight over SWO, so the two were racing and the wrapper had to reconstruct
  "did the suite actually report?" by scanning stdout for CppUTest's own
  closing line. The status was squeezed through a process exit code, so a
  failure count wrapped mod 256. And a run that faulted before the call was
  anonymous: no status, no indication of where it stopped.

  A record on the same stream as the report has none of that. It arrives
  *behind* every byte of text that preceded it, so seeing the verdict means the
  report is complete — no scanning, no heuristics. It carries a full-width
  status. It costs the core no time, where every semihosting call halts it. And
  because the harness is told which test started, a run that never finishes can
  name the test it stopped in.
- **The event channel is port 15, and the records are text.** Port 15 rather
  than the next one free: ports 0 and 1 are the report, and low ports are where
  firmware's own tracing goes (`board.c` writes to port 0), so the harness's
  control plane sits clear of anything a board adds later. `ITM_TPR` gates
  ports 8–31 against *unprivileged* writes only, and this image runs privileged
  throughout, so a high port needs nothing extra. The records are newline-framed
  ASCII rather than a packed binary: they are self-framing, they read as
  themselves in a raw capture, and a decoder that meets a tag it does not know
  ignores it, so the format can grow.
- **The argv arrives as memory, not as a semihosting call.** OpenOCD stamps it
  into `.test_data` with a second `load_image` before the core is started, and
  the image reads it once in `main()`: a magic word, then each argument
  NUL-terminated, then an empty one ending the list. Every flag CppUTest
  defines — `-v`, `-g`, `-n`, `-r` — then works on the board exactly as it does
  on the host, with no rebuild to change what runs.

  `SYS_GET_CMDLINE` would do the same job and was tried first, but it halts the
  core to service the call and carries the arguments as one string through
  Tcl's quoting, so an argument could contain no whitespace, brace or
  backslash. A block of memory has none of that: the delimiter is a NUL, so
  `-g "Two Words"` survives, and the core never stops. It is moot now — with
  the verdict on SWO there is no semihosting enabled for it to use — but it is
  the reason the arguments were never routed through one.
- **`.test_data` is in SRAM_D3, and a magic word is what makes it
  trustworthy.** D3 because a debug host can only write memory the part brings
  up by itself: D2 SRAM comes out of reset unclocked and stays that way until
  `memoryInit()` enables it, long after the write happens, while D3 has no
  clock gate — and this image runs no BDMA, so the region is otherwise idle.
  It is `(NOLOAD)` and outside `.bss`, so neither loading the image nor the
  reset path disturbs it, which is exactly why the magic is needed: cold RAM
  holds whatever it powered up with, and without the guard an unstamped run
  would read that as its argv. `main()` clears the word once it has parsed the
  area, so the arguments cannot be picked up a second time by a run that set
  none. Same guard, same reasoning as the persistent region in
  `sections_cm7.ld`.

  Its address and size come from `__test_data_start`/`__test_data_end` in the
  ELF, read the same way the entry point is, so the capacity is stated once —
  in the linker script — and `target_test.py` reports arguments that do not fit
  against the real number rather than a constant copied into it.
- **`ctest` runs a generated wrapper, not the driver directly, and knows
  nothing about the board.** `test/target/CMakeLists.txt` generates
  `rfx_target_tests` (no suffix) beside `rfx_target_tests.elf`: a `sh` script
  fixing what belongs to this build — the probe, the board script, the image,
  the trace clock — and forwarding its own arguments to `target_test.py` after
  a `--`. What `ctest` invokes is then indistinguishable in shape from the host
  binary, arguments in and exit status out, which is also why `-v` now sits on
  the `add_test()` line rather than compiled into the image. A wrapper rather
  than an environment variable because `ctest` cannot forward arguments to a
  test command at all, and threading them through the environment would make
  the on-target suite the one that is driven differently from every other.
- **The wrapper owns OpenOCD's lifetime, because nothing else ends it.** The
  board script starts the image and stops; OpenOCD then sits in its server loop
  for the whole run, since nothing the image does halts the core. The wrapper
  waits for whichever comes first — the closing record, OpenOCD dying, or its
  own `--timeout` — and stops OpenOCD on every path out, including Ctrl-C.
  OpenOCD's exit status therefore means nothing here beyond "it died before the
  run finished", which is itself a diagnosis: it is how a missing board reads.

  The wrapper's `--timeout` (45 s, `RFX_TARGET_TEST_TIMEOUT`) is what ends a
  run that faults or hangs, naming the test it stopped in. The `TIMEOUT`
  property on the ctest entry (60 s, `RFX_TARGET_TEST_BACKSTOP`) is a backstop
  that should never fire and covers only a wrapper stuck itself; CMake refuses
  a configuration where it is not the larger of the two, since ctest killing
  the wrapper mid-diagnosis would leave the OpenOCD it was about to stop
  holding the probe.
- **`test/target/target_test.py` drives the run** — no GDB. It owns the OpenOCD
  process, a FIFO for the SWO capture, and the ITM demux. OpenOCD gets two
  `-f` scripts, both from the board directory: `openocd.cfg`, which brings the
  probe and target up and is the same file an interactive session or an
  `openocd-flash` uses, then `cpputest.cfg`, which loads the RAM image, arms
  SWO and starts it. Only the second is a template — the wrapper formats it
  per run and writes the result beside the FIFO — and only the second is
  specific to the tests, so the board bring-up has a single copy every path
  shares. They are wired through `RFX_OPENOCD_CONFIG` and `RFX_CPPUTEST_CONFIG`
  to the wrapper's `--openocd-config` and `--cpputest-config`. A bare
  `add_test()` cannot do those concurrently, nor read the ELF entry point, nor
  stop OpenOCD when the run is over, nor tell a failing suite apart from a run
  that never happened.
  The three outcomes it has to separate — a suite that failed, a board that was
  never reached, an image that hung — are exactly the three the records
  distinguish: a verdict, no verdict and a dead OpenOCD, no verdict and a live
  one.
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
  exit.
- **The `ctest` entry is registered only when OpenOCD and Python3 are found.**
  A machine that can build for the board may not have a probe or the runner
  interpreter; without either the image still configures and builds, and there
  is simply no test to run.
### SWO

The test image reports over SWO; the capture and decode path is
`test/target/target_test.py` and `src/targets/DEVEBOX/cpputest.cfg`. What
follows is the H7-specific ground that path shares with an interactive debug
session, kept here because the findings cost a lot to establish.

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
  mww 0xE0000E00 0x8003                         # TER: ports 0, 1 and 15
  stm32h7x.swo configure -protocol uart -formatter 0 \
      -traceclk 480000000 -pin-freq 2000000 -output <file>
  stm32h7x.swo enable
  ```
  A port missing from TER is not an error anywhere: `ITM_SendBuf()` checks TER
  and returns, so the image writes and nothing receives. Leaving bit 15 out
  costs the run its verdict and nothing says so — it reads as a hang.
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
- **The channel still loses about one byte per run, and the wire speed only
  decides how often.** Measured by capturing the raw ITM stream during a run
  with one failing test — a burst of diagnostic text — and decoding it by hand:
  a stimulus packet's header arrives with its payload byte missing, so the
  decoder takes the next packet's header as that payload and the stream is a
  byte out until the next sync. One byte lost costs two: its own, and the first
  byte of whatever follows. It shows up as a mangled line in the report.

  Ten runs at each speed, counting mangled lines: **8 MHz → 2.0 per run,
  2 MHz → 1.0, 1 MHz → 1.0**. Halving the wire speed from 8 MHz halves the
  loss; halving it again does nothing, so the floor is not the sampling and not
  the bandwidth. `RFX_SWO_HZ` is 2 MHz because that is where the improvement
  stops, not because it is enough to be safe.

  This is why the closing record is sent three times (`reportExit()`): losing
  it would turn a finished run into a timeout, which is the one loss that
  changes a verdict rather than a line of text. Every other record is
  expendable — losing one costs a line of the wrapper's failure summary. It
  predates the event channel: the same measurement on the semihosting version,
  same board, loses bytes the same way.

## Verification

Both suites run end to end, on this machine with a DEVEBOX (STM32H743) on an
ST-Link V3.

`ctest --preset host-test` — 17 cases, registered and passing individually.

`ctest --preset devebox-test` — the image loads into RAM, runs, and passes in
about 1.4 s:

```
1/1 Test #1: rfx_target_tests .................   Passed    1.33 sec
```

Four paths were exercised deliberately:

- **Pass.** Exit status 0 all the way from `runTests()` through the `EXT`
  record to the wrapper to `ctest`, and the console report on stdout unchanged
  from what the host binary would print.
- **Failure.** A deliberately failing `TEST()`, added under `test/unit/` as a
  throwaway probe and removed once this was confirmed (nothing named
  `spike_test.cpp` is part of the tree), gives `ctest` a failure and puts
  CppUTest's full diagnostic — file, line, expected and actual — in the
  captured output, with the records naming the case on stderr:
  ```
  test/unit/spike_test.cpp:7: error: Failure in TEST(Spike, DeliberateFailure)
	  LONGS_EQUAL(42, 7) failed
	  expected <42 (0x2a)>
	  but was  < 7 (0x7)>
  Errors (1 failures, 19 tests, 19 ran, 2032 checks, 0 ignored, 0 filtered out, 0 ms)
  ...
  Spike.DeliberateFailure: test/unit/spike_test.cpp:7
  1 on-target test failure(s)
  ```
- **Hang.** The same probe with `while (spin) { }` in it, run with a short
  `--timeout`, ends the run at the deadline and names where it stopped —
  `no verdict within 8s while running Spike.HangsForever` — with `pgrep openocd`
  empty afterwards and the probe free for the next run. This is the path the
  semihosting version could not report on at all.
- **No board.** OpenOCD failing to reach a target reports the run as not having
  happened, rather than as a test failure.

A build host with no OpenOCD or Python3 on `PATH` configures and builds the
image, generates no wrapper and registers no `ctest` entry, with a status line
saying so.

The argv path was exercised the same way, running the wrapper by hand:

- **Filters reach the image.** `rfx_target_tests -v -g Version` runs those four
  and reports `14 filtered out`; `-v -g Math -n ConstrainClampsToRange` narrows
  to the one, proving four arguments survive the round trip and the split.
  Same binary, no rebuild between them.
- **An argument can carry whitespace.** `-g "Two Words"` reaches the image as
  one filter — CppUTest matches nothing and says so, rather than objecting to
  an unknown option, which is what a split argument would have produced.
- **A bare invocation is the whole suite**, non-verbose — argv[0] alone, which
  is also what a GDB session that stamps nothing gets.
- **The magic word is spent.** Reading `__test_data_start` back after a run
  (`mdw 0x38000000 6`) shows `00000000` where the magic was, with the arguments
  behind it untouched: a later run that stamps nothing sees no magic and runs
  unfiltered rather than inheriting them.
- **A filter that matches nothing** ends the run with CppUTest's own
  `Errors (ran nothing, …)` and its explanatory note, and exits 1. Worth naming
  because it is the one failing verdict that carries no failure behind it: the
  records say the suite started, ran nothing and returned nonzero, so the
  wrapper says so outright — `No test ran: nothing matched the filter, out of
  18 in the image` — rather than reporting a board that was never reached.
- **An argument the runner does not know** (`--nonsense`) puts CppUTest's usage
  on stdout and exits 1 in about 1.3 s. Worth naming separately from the filter
  case: no suite starts, so there is no tally behind the failure either, and
  the two are told apart by whether `FIN` arrived at all.

Image size:

```
SRAM:   101452 B / 512 KB  19.35%
DTCM:     4104 B / 128 KB   3.13%
SRAM_D2:   128 KB / 288 KB  44.44%   (the heap)
```

One `SRAM` line, not separate `FLASH`/`SRAM` ones: `--print-memory-usage`
reports against the region's real name, and `FLASH`/`BULK` are aliases onto
the same 512K pool (see above) — confirmed by reproducing the same
`REGION_ALIAS`/`AT>` pattern against upstream `ld` directly.

The event channel costs **728 B**, measured against the same tree with the
semihosting exit in its place (100724 B → 101452 B): the `TestOutput` subclass,
the runner that installs it, and the formatting.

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
load
set $pc = &Reset_Handler
continue
```

A hand-driven run never appears to end: nothing halts the core, so the image
parks in the loop at the end of `main()` and GDB simply keeps running. The
verdict is on port 15, which GDB does not decode — read it by breaking on
`reportExit` and looking at `status`, or run the wrapper, which is what the
channel is for.

Nothing stamps `.test_data` here, so a hand-driven run takes no arguments: the
whole suite, without the per-test commentary. To filter one, run the wrapper
instead — or write the area by hand, `{'ARGS'} <arg> NUL … NUL` at
`__test_data_start`.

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
  real, is harder, though less so than it was: nothing in the reporting path
  halts the core any more, so a test thread writing to ITM no longer stops
  every other thread with it. What is left of the objection is the closing
  record, which needs a context where the suite is genuinely over. It deserves
  its own design pass once the bare model has real coverage on top of it.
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
