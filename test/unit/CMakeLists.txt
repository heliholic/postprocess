# Every test in the tree lives here, whichever binary runs it.
#
# A file covers a feature, not a source file. There is no correspondence to
# src/ to maintain: a feature spanning several headers is one test file, and a
# feature large enough to need several is several. Name the file for the
# behaviour it establishes.
#
# A test is COMMON unless it cannot be — see rfx_test_sources() in the parent
# CMakeLists for what HOST and TARGET mean. Note against each entry that is
# neither what confines it.
#
# The runner's main() is test/main.cpp, not here: each test binary supplies its
# own, and the on-target binary needs a different one.

rfx_test_sources(
    COMMON
        math_test.cpp
        type_test.cpp
        version_test.cpp
    TARGET
        # Subject is the image on silicon, so it has no meaning on the host.
        boot_test.cpp
        # DWT CYCCNT timing of the float math kernels; needs the debug block.
        math_speed_test.cpp
)
