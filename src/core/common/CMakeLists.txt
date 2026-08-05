# Shared headers the rest of the tree includes: the prelude, types, memory
# placement, the boardInit() hook, and the RTOS facade.
#
# Header-only, included as "core/common/<name>.h". The include root is src/,
# carried by rfx::common.

target_sources(rfx_core INTERFACE
    # add .cpp files here
)
