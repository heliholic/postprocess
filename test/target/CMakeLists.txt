# The on-target test image, and the ctest entry that runs it on a board.
#
# The image is loaded into RAM over the debug link and run from there, never
# flashed. Its argv is written into memory ahead of it (.test_data), and
# everything it has to say goes out over SWO (ITM): the report as text, the
# run's progress and verdict as records on a channel of their own — see
# docs/on-target-tests.md and test/target/target_test.py.
#
# SOURCES is what the image is made of, and nothing else: the entry point, the
# argv it reads out of memory, the heap and the event channel. Every test it
# runs comes from test/unit/, added by rfx_test_sources() from there.
#
# CppUTest::CppUTest only, never CppUTestExt: test/CMakeLists.txt does not
# build the mocking extension for a target build.

rfx_add_target_tests(rfx_target_tests
    SOURCES
        main.cpp
        argparse.cpp
        events.cpp
        syscalls.c
    LINKER_SCRIPT "${CMAKE_SOURCE_DIR}/src/core/platform/linker/${RFX_MCU}-ram.ld"
    LIBS CppUTest::CppUTest
)

# The test tree's own root, so a shared fixture header resolves the same way it
# does for the host binary.
target_include_directories(rfx_target_tests PRIVATE "${CMAKE_SOURCE_DIR}/test")

# Running needs a board on a debug probe, which a machine that can build for
# one may not have. Register the test only when the tooling to drive it exists,
# so a build host without OpenOCD or Python configures and builds the image
# cleanly and simply has no on-target test to run.
find_program(RFX_OPENOCD openocd DOC "OpenOCD, for running the on-target tests")
find_package(Python3 COMPONENTS Interpreter)

if(NOT RFX_OPENOCD OR NOT Python3_Interpreter_FOUND)
    message(STATUS
        "OpenOCD or Python3 not found — building the on-target test image, but "
        "not registering a ctest entry to run it")
    return()
endif()

if(NOT RFX_TRACECLK_HZ)
    message(FATAL_ERROR
        "RFX_TRACECLK_HZ is unset. The board target.cmake must define it "
        "(OpenOCD -traceclk for SWO capture).")
endif()

if(NOT RFX_SWO_HZ)
    message(FATAL_ERROR
        "RFX_SWO_HZ is unset. The board target.cmake must define it "
        "(OpenOCD -pin-freq for SWO capture).")
endif()

if(NOT EXISTS "${RFX_OPENOCD_CONFIG}")
    message(FATAL_ERROR
        "RFX_OPENOCD_CONFIG is missing (${RFX_OPENOCD_CONFIG}). "
        "The board directory must provide openocd.cfg to reach the board.")
endif()

if(NOT EXISTS "${RFX_CPPUTEST_CONFIG}")
    message(FATAL_ERROR
        "RFX_CPPUTEST_CONFIG is missing (${RFX_CPPUTEST_CONFIG}). "
        "The board directory must provide cpputest.cfg for on-target tests.")
endif()

# How long a run may go without its closing record before the wrapper calls it
# hung. Two numbers, because two things can hang: the board, which the wrapper
# handles, and the wrapper, which only ctest can. The backstop must stay the
# larger of the two, or ctest kills the wrapper mid-diagnosis and the OpenOCD
# it was about to stop outlives it, holding the probe.
set(RFX_TARGET_TEST_TIMEOUT 45 CACHE STRING
    "Seconds the on-target wrapper waits for a run to report its verdict")
set(RFX_TARGET_TEST_BACKSTOP 60 CACHE STRING
    "Seconds ctest waits for the on-target wrapper itself")

if(RFX_TARGET_TEST_BACKSTOP LESS_EQUAL RFX_TARGET_TEST_TIMEOUT)
    message(FATAL_ERROR
        "RFX_TARGET_TEST_BACKSTOP (${RFX_TARGET_TEST_BACKSTOP}) must exceed "
        "RFX_TARGET_TEST_TIMEOUT (${RFX_TARGET_TEST_TIMEOUT}), or ctest kills "
        "the wrapper before it can report a hung run and stop OpenOCD.")
endif()

# A runnable stand-in for the image, so a caller drives it the way it drives
# the host binary: arguments in, report out, exit status of the suite. It fixes
# what belongs to this build — the probe, the board scripts, the image — and
# forwards the rest, which is written into the image as its argv.
set(wrapper "$<TARGET_FILE_DIR:rfx_target_tests>/rfx_target_tests")

file(GENERATE OUTPUT "${wrapper}"
    CONTENT "#!/bin/sh
exec \"${Python3_EXECUTABLE}\" \\
    \"${CMAKE_SOURCE_DIR}/test/target/target_test.py\" \\
    --openocd \"${RFX_OPENOCD}\" \\
    --openocd-config \"${RFX_OPENOCD_CONFIG}\" \\
    --cpputest-config \"${RFX_CPPUTEST_CONFIG}\" \\
    --readelf \"${CMAKE_READELF}\" \\
    --image \"$<TARGET_FILE:rfx_target_tests>\" \\
    --traceclk ${RFX_TRACECLK_HZ} \\
    --pin-freq ${RFX_SWO_HZ} \\
    --timeout ${RFX_TARGET_TEST_TIMEOUT} \\
    -- \"$@\"
"
    FILE_PERMISSIONS
        OWNER_READ OWNER_WRITE OWNER_EXECUTE
        GROUP_READ GROUP_EXECUTE
        WORLD_READ WORLD_EXECUTE
)

# One coarse test per run, not one per TEST(). Enumerating cases the way
# cpputest_discover_tests() does means running the binary to ask it, which here
# means a full load-and-run on the board — and the answer would be a list ctest
# could only re-run the same way, one board round trip each. The per-case
# detail is in the report the run streams out, which ctest captures.
#
# -v names every test as it runs. The console is a one-way stream with no way
# to ask afterwards which case a failure came from, so the running commentary
# is the only record of what happened before a hang.
add_test(NAME rfx_target_tests COMMAND "${wrapper}" -v)

set_tests_properties(rfx_target_tests PROPERTIES
    # There is one debug probe, and a run drives it exclusively from reset to
    # exit. Two runs at once would fight over it.
    RUN_SERIAL TRUE

    # A backstop that should never fire. An image that faults, or hangs before
    # its last record, never tells the wrapper the run is over — and the
    # wrapper's own --timeout is what ends it, naming the test it stopped at
    # and stopping OpenOCD so the next run finds the probe free. This one only
    # covers a wrapper that is itself stuck, which kills the wrapper alone.
    TIMEOUT ${RFX_TARGET_TEST_BACKSTOP}
)
