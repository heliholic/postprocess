# The on-target test image, and the ctest entry that runs it on a board.
#
# The image is loaded into RAM over the debug link and run from there, never
# flashed. It reports for itself over semihosting: stdout carries the CppUTest
# report and SYS_EXIT_EXTENDED carries the failure count — see
# docs/on-target-tests.md.
#
# SOURCES is what the image is made of, and nothing else: the entry point, the
# heap and the semihosting channel. Every test it runs comes from test/unit/,
# added by rfx_test_sources() from there.
#
# CppUTest::CppUTest only, never CppUTestExt: test/CMakeLists.txt does not
# build the mocking extension for a target build.

rfx_add_target_tests(rfx_target_tests
    SOURCES
        _sbrk.c
        main.cpp
        semihost_write.c
        semihosting.c
    LINKER_SCRIPT "${CMAKE_SOURCE_DIR}/src/core/platform/linker/${RFX_MCU}-ram.ld"
    LIBS CppUTest::CppUTest
)

# The test tree's own root, so a shared fixture header resolves the same way it
# does for the host binary.
target_include_directories(rfx_target_tests PRIVATE "${CMAKE_SOURCE_DIR}/test")

# Running needs a board on a debug probe, which a machine that can build for
# one may not have. Register the test only when the tooling to drive it exists,
# so a build host without OpenOCD configures and builds the image cleanly and
# simply has no on-target test to run.
find_program(RFX_OPENOCD openocd DOC "OpenOCD, for running the on-target tests")

if(NOT RFX_OPENOCD)
    message(STATUS
        "OpenOCD not found — building the on-target test image, but not "
        "registering a ctest entry to run it")
    return()
endif()

# One coarse test per run, not one per TEST(). Enumerating cases the way
# cpputest_discover_tests() does means running the binary to ask it, which here
# means a full load-and-run on the board — and the answer would be a list ctest
# could only re-run the same way, one board round trip each. The per-case
# detail is in the report the run streams out, which ctest captures.
add_test(NAME rfx_target_tests
    COMMAND "${CMAKE_COMMAND}"
            -D "RFX_OPENOCD=${RFX_OPENOCD}"
            -D "RFX_OPENOCD_CONFIG=${RFX_OPENOCD_CONFIG}"
            -D "RFX_READELF=${CMAKE_READELF}"
            -D "RFX_TEST_ELF=$<TARGET_FILE:rfx_target_tests>"
            -P "${CMAKE_SOURCE_DIR}/cmake/target-test.cmake"
)

set_tests_properties(rfx_target_tests PROPERTIES
    # There is one debug probe, and a run drives it exclusively from reset to
    # exit. Two runs at once would fight over it.
    RUN_SERIAL TRUE

    # An image that faults, or hangs before reaching semihostExit(), never
    # hands OpenOCD a status to exit with, so the run would otherwise wait for
    # a board that is never going to answer.
    TIMEOUT 60
)
