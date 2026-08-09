# Runs the on-target test image on a board and reports its result. Run in
# script mode, which is how the ctest entry in test/target/CMakeLists.txt
# invokes it:
#   cmake -DRFX_OPENOCD=<openocd> -DRFX_OPENOCD_CONFIG=<cfg>
#         -DRFX_READELF=<readelf> -DRFX_TEST_ELF=<elf>
#         -P cmake/target-test.cmake
#
# The image is never flashed. It is written straight into RAM over the debug
# link and run from there, so a run costs a memory write rather than an erase
# and program cycle, and the board's flash keeps whatever firmware it had.
#
# The image reports for itself over ARM semihosting: its stdout is the test
# report, and it ends with SYS_EXIT_EXTENDED carrying CppUTest's failure count.
# OpenOCD services both, forwarding the output to its own stdout and exiting
# with the status it was handed — so the whole run is one process whose exit
# code is already the answer, and this script only has to set it up and
# translate the result.

cmake_minimum_required(VERSION 3.24)

foreach(var RFX_OPENOCD RFX_OPENOCD_CONFIG RFX_READELF RFX_TEST_ELF)
    if(NOT DEFINED ${var})
        message(FATAL_ERROR "target-test.cmake: ${var} must be set")
    endif()
endforeach()

if(NOT EXISTS "${RFX_TEST_ELF}")
    message(FATAL_ERROR "target-test.cmake: no test image at ${RFX_TEST_ELF}")
endif()

# Where to start executing. Taken from the image's own ELF header rather than
# named here, so it follows ENTRY() in the linker script.
#
# `reset halt` leaves the core at the reset vector of whatever is in flash; the
# RAM image is reached by pointing the PC at its entry instead. Nothing else
# needs priming by hand — Reset_Handler sets its own SP as its first
# instruction, and SystemInit() repoints VTOR at the image's own vector table.
execute_process(
    COMMAND "${RFX_READELF}" -h "${RFX_TEST_ELF}"
    OUTPUT_VARIABLE elf_header
    RESULT_VARIABLE readelf_result
    OUTPUT_STRIP_TRAILING_WHITESPACE
)

if(NOT readelf_result EQUAL 0)
    message(FATAL_ERROR "target-test.cmake: could not read ${RFX_TEST_ELF}")
endif()

if(NOT elf_header MATCHES "Entry point address:[ \t]*0x([0-9a-fA-F]+)")
    message(FATAL_ERROR
        "target-test.cmake: ${RFX_TEST_ELF} declares no entry point")
endif()

# Bit 0 of the entry address is the Thumb bit, not part of the address. On
# Cortex-M the PC register holds the address alone — the instruction set lives
# in the xPSR T bit — so a debugger writing the raw ELF entry would set a
# misaligned PC.
math(EXPR entry_pc "0x${CMAKE_MATCH_1} & 0xFFFFFFFE" OUTPUT_FORMAT HEXADECIMAL)

# `reset halt` before every load: AXI SRAM is cached, and writing fresh code
# into it over the debug port bypasses the CPU's caches, so a stale line from a
# previous run could otherwise survive into this one. A core reset turns the
# caches off; SystemInit() re-enables them later in the same boot, invalidating
# as it does.
#
# Semihosting is armed before the core is released, since the image's very
# first output arrives before anything here could react to it.
#
# Output is captured as well as echoed. OpenOCD's exit status alone cannot say
# whether a run happened: a suite with one failing test and an OpenOCD that
# never reached the board both leave 1, so the verdict is read from the
# report instead, and the status only decides whether to look.
execute_process(
    COMMAND "${RFX_OPENOCD}"
            -f "${RFX_OPENOCD_CONFIG}"
            -c "init"
            -c "reset halt"
            -c "load_image ${RFX_TEST_ELF}"
            -c "arm semihosting enable"
            -c "reg pc ${entry_pc}"
            -c "resume"
    OUTPUT_VARIABLE run_output
    ERROR_VARIABLE run_output
    ECHO_OUTPUT_VARIABLE
    ECHO_ERROR_VARIABLE
    RESULT_VARIABLE result
)

if(result EQUAL 0)
    return()
endif()

# CppUTest's own closing line, which only a suite that ran to the end prints.
if(run_output MATCHES "Errors \\(([0-9]+) failures")
    message(FATAL_ERROR "${CMAKE_MATCH_1} on-target test(s) failed")
endif()

message(FATAL_ERROR
    "The on-target run did not complete (OpenOCD exited ${result}).\n"
    "The board must be attached and powered, with no other process holding "
    "the debug probe.")
