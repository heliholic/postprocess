# SWO console. Board builds only, same reasoning and guard as core/rtos/ and
# core/syscalls/: it programs CoreSight registers by way of
# core/common/system.h's register map, which does not exist on a host build.

if(RFX_TARGET)
    target_sources(rfx_core INTERFACE
        "${CMAKE_CURRENT_SOURCE_DIR}/console_swo.c"
    )
endif()
