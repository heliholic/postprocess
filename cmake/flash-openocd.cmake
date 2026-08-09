# Writes a firmware image to the board over OpenOCD, using the debug probe
# rather than USB DFU. Run in script mode:
#   cmake -DRFX_OPENOCD=<openocd> -DRFX_OPENOCD_CONFIG=<cfg> -DRFX_IMAGE=<elf>
#         -P cmake/flash-openocd.cmake
#
# Unlike cmake/flash-dfu.cmake's DFU path, the image here is the .elf:
# OpenOCD's `program` command reads load addresses straight out of it, so
# there is no separate flash origin to pass in.

cmake_minimum_required(VERSION 3.24)

foreach(var RFX_OPENOCD_CONFIG RFX_IMAGE)
    if(NOT DEFINED ${var})
        message(FATAL_ERROR "flash-openocd.cmake: ${var} must be set")
    endif()
endforeach()

if(NOT RFX_OPENOCD)
    message(FATAL_ERROR
        "OpenOCD was not found. Flashing over the debug probe needs it on "
        "PATH; install it and configure again.")
endif()

if(NOT EXISTS "${RFX_IMAGE}")
    message(FATAL_ERROR "flash-openocd.cmake: no image at ${RFX_IMAGE}")
endif()

get_filename_component(image "${RFX_IMAGE}" NAME)
message(STATUS "Flashing ${image} over OpenOCD")

execute_process(
    COMMAND "${RFX_OPENOCD}"
            -f "${RFX_OPENOCD_CONFIG}"
            -c "program ${RFX_IMAGE} verify reset exit"
    RESULT_VARIABLE result
)

if(NOT result EQUAL 0)
    message(FATAL_ERROR
        "OpenOCD failed (${result}). The board must be attached and powered, "
        "with no other process holding the debug probe.")
endif()
