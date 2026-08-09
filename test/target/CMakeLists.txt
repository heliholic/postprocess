# The on-target test image.
#
# The image is loaded into RAM over the debug link and run from there, never
# flashed. It reports for itself over semihosting: stdout carries the CppUTest
# report and SYS_EXIT_EXTENDED carries the failure count.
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
