# ITM stimulus-port write helpers. Board builds only.

if(RFX_TARGET)
    target_sources(rfx_core INTERFACE
        "${CMAKE_CURRENT_SOURCE_DIR}/itm.c"
    )
endif()
