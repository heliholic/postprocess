# On-target test image. Phase 0 spike: proves GoogleTest boots and runs on
# target at all, before any console or exit-signal infrastructure exists.

rfx_add_target_tests(rfx_target_tests
    SOURCES
        _sbrk.c
        main.cpp
        spike_test.cpp
        wide_stdio_stubs.c
    LINKER_SCRIPT "${CMAKE_SOURCE_DIR}/src/core/platform/linker/${RFX_MCU}-test.ld"
    LIBS GTest::gtest
)
