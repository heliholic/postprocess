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

## Open

Mapped, not built. Each depends on the one before it working first.

- **Headless SWO console.** Firmware self-configures TPI/ITM registers in C
  (mirroring [debug/swo/cortex-m7.init](../src/debug/swo/cortex-m7.init)'s
  register writes, which today only run from a debugger's `preLaunchCommands`
  and so don't help a headless run) and routes `_write()` there. Writes must
  be bounded-retry-then-drop: SWO is lossy/best-effort, and a write must never
  spin forever waiting for a listener that isn't attached.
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
  does, arms SWO capture *before* resuming the core (anything emitted before
  capture is armed is dropped, not buffered, per the bounded-retry write
  above), streams output live, watches for the semihosting exit, and
  translates it to a process exit code.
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
