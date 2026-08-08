# On-target test image. Started as a Phase 0 spike proving GoogleTest boots
# and runs on target at all; now also carries its own SWO console (see
# core/console/) so that output is visible headless. Still no exit-signal
# channel — see docs/on-target-gtest.md.

rfx_add_target_tests(rfx_target_tests
    SOURCES
        _sbrk.c
        console_write.c
        main.cpp
        spike_test.cpp
        wide_stdio_stubs.c
    LINKER_SCRIPT "${CMAKE_SOURCE_DIR}/src/core/platform/linker/${RFX_MCU}-test.ld"
    LIBS GTest::gtest
)
