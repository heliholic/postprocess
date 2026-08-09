# Fast trig/exp/log approximations and small numeric helpers (clamp, slew)
# used throughout core and helios. trig.c and explog.c are separate algorithm
# families — range-reduced polynomials vs. a bit-trick float decomposition —
# split into their own translation units; both are declared together in
# math.h.
#
# Pure C, no hardware dependency, so it builds — and is unit tested — on the
# host as well as on target.

target_sources(rfx_core INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/trig.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/explog.c"
)
