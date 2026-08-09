# Helpers for building an on-target test image.
#
# This image is never flashed. It is loaded straight into RAM over the debug
# link and run from there under a debugger, so unlike rfx_add_firmware() it
# emits no .hex/.bin and no `flash` target, and it skips check_no_double.cmake
# — the test framework's own internals use `double` (CppUTest formats every
# reported value through a double path) for reasons that have nothing to do
# with the code under test.

# rfx_add_target_tests(<name> SOURCES ... LINKER_SCRIPT <path> [LIBS ...])
#
# Build an ELF meant to be loaded straight into RAM and run under a debugger.
function(rfx_add_target_tests name)
    cmake_parse_arguments(ARG "" "LINKER_SCRIPT" "SOURCES;LIBS" ${ARGN})

    if(NOT ARG_LINKER_SCRIPT)
        message(FATAL_ERROR "rfx_add_target_tests(${name}): LINKER_SCRIPT is required")
    endif()

    add_executable(${name} ${ARG_SOURCES})
    set_target_properties(${name} PROPERTIES SUFFIX ".elf")

    # rfx::main is skipped, same reasoning test/CMakeLists.txt already
    # documents for the host binary: the test image brings its own main()
    # (test/target/main.cpp).
    target_link_libraries(${name} PRIVATE rfx::helios ${ARG_LIBS})
    rfx_apply_warnings(${name})

    # <mcu>-ram.ld pulls in the shared section layout with INCLUDE, which
    # searches the -L paths rather than the including script's directory.
    get_filename_component(linker_dir "${ARG_LINKER_SCRIPT}" DIRECTORY)

    target_link_options(${name} PRIVATE
        -T${ARG_LINKER_SCRIPT}
        -L${linker_dir}
        -Wl,--gc-sections
        -Wl,--print-memory-usage
        -Wl,--no-warn-rwx-segments
        -Wl,-Map=$<TARGET_FILE_DIR:${name}>/${name}.map
        --specs=nano.specs
        --specs=nosys.specs
    )

    set_target_properties(${name} PROPERTIES
        LINK_DEPENDS "${ARG_LINKER_SCRIPT};${linker_dir}/sections_cm7.ld")

    if(RFX_LTO)
        set_target_properties(${name} PROPERTIES INTERPROCEDURAL_OPTIMIZATION TRUE)
    endif()

    add_custom_command(TARGET ${name} POST_BUILD
        COMMAND ${CMAKE_SIZE} --format=berkeley $<TARGET_FILE:${name}>
        COMMENT "${name}.elf section sizes"
        VERBATIM
    )
endfunction()
