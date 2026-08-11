# STM32H723 reference board.
#
# Data only: sets variables and nothing else. Read at top-level scope before
# any target exists.
#
# The board declares the part it is built around. Everything downstream is
# derived and cannot be overridden. RFX_MCU selects:
#
#   cmake/mcu/<mcu>.cmake                  -mcpu, FPU, float ABI, part defines,
#                                          and which CMSIS files the part takes
#   src/core/platform/startup/             ST's startup file and this
#                                          firmware's own bring-up for the part
#   src/core/platform/linker/<mcu>.ld      memory map and section layout
#
# Only board-level facts belong here: the sources describing this hardware, and
# defines specific to the board rather than to the part.

# MCU fitted on this board.
set(RFX_MCU STM32H723xG)

# The clock speeds on this platform.
set(RFX_MCU_HZ 520000000)
set(RFX_HSE_HZ 8000000)

# Clock speeds for SWO debugging.
set(RFX_TRACECLK_HZ 260000000)
set(RFX_SWO_HZ 2000000)

# System View Description for the debugger
set(RFX_SVD_FILE "stm32h723.svd")


## Files and defines specific to this board

set(RFX_TARGET_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/board.c"
)

set(RFX_TARGET_DEFINES
    # Board-specific defines go here; part-wide ones come from the MCU.
)
