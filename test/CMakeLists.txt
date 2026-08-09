# Host unit tests (RFX_BUILD_TESTS). CppUTest is fetched once here so the
# on-target image can share the same pin and the same test/unit/ tree later.
#
# One framework for both, so a curated subset of test/unit/*.cpp can be
# compiled into a target image as well as the host binary. CppUTest suits the
# on-target side, which is size-bound: it formats through its own SimpleString
# and printf, linking no part of libstdc++'s <iostream> and locale machinery.
#
# The host binary links rfx::helios but not rfx::main: it brings its own main()
# from test/main.cpp.

include(FetchContent)

# Pinned to a commit rather than to v4.0: v4.0 (2022) declares
# cmake_minimum_required(VERSION 3.1), pushes its own CFLAGS/CXXFLAGS into the
# consuming build, and builds its own test suite and examples unconditionally.
# Post-4.0 master is PROJECT_IS_TOP_LEVEL-aware (so it builds the library and
# nothing else here), exports namespaced CppUTest::CppUTest targets, and
# touches no global flags. No tagged release carries that yet.
FetchContent_Declare(cpputest
    GIT_REPOSITORY https://github.com/cpputest/cpputest.git
    GIT_TAG        82c7db525f2da2d50944463758d3183b0ede2338
    FIND_PACKAGE_ARGS NAMES CppUTest
)
FetchContent_MakeAvailable(cpputest)

# CppUTest's headers use C-style casts throughout, and its assertion macros
# expand into the including translation unit — so -Wold-style-cast fires on
# our own test sources, at RFX_WERROR as an error. Third-party code is never
# held to this project's warning settings (see RFXWarnings.cmake); marking the
# include directories SYSTEM is how that rule reaches a header-borne macro.
#
# INTERFACE_SYSTEM_INCLUDE_DIRECTORIES rather than the SYSTEM target property,
# which needs CMake 3.25 while this project requires 3.24. Skipped when
# FIND_PACKAGE_ARGS satisfied the dependency instead: an IMPORTED target's
# includes are already SYSTEM.
foreach(lib CppUTest CppUTestExt)
    if(TARGET ${lib})
        get_target_property(dirs ${lib} INTERFACE_INCLUDE_DIRECTORIES)
        set_property(TARGET ${lib} APPEND
            PROPERTY INTERFACE_SYSTEM_INCLUDE_DIRECTORIES ${dirs})
    endif()
endforeach()

add_executable(rfx_tests main.cpp)

target_include_directories(rfx_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(rfx_tests PRIVATE
    rfx::helios
    CppUTest::CppUTest
    CppUTest::CppUTestExt
)
rfx_apply_warnings(rfx_tests)

# CppUTest.cmake comes from CppUTest's own cmake/Modules, which it appends
# to CMAKE_MODULE_PATH in the parent scope when built as a subproject.
include(CppUTest)
cpputest_discover_tests(rfx_tests DETAILED ON)

# Which binary this build populates, and which categories of test it can run.
# The TARGET category is reserved for the on-target image; those sources are
# skipped here.
set(rfx_test_binary rfx_tests)
set(rfx_test_categories COMMON HOST)

# rfx_test_sources(COMMON <src>... HOST <src>... TARGET <src>...)
#
# Add test sources to the binary this build produces, taking only the
# categories that binary can run.
#
# A test is COMMON unless it cannot be. HOST is for a test needing something
# only a hosted environment has — a filesystem, real threads, host-sized
# memory — or one whose subject is a host-side fake. TARGET is for a test whose
# subject is the silicon: real registers, DMA, cache behaviour, true timing.
#
# A COMMON test that touches hardware needs a seam, fake on the host and the
# real driver on target; that seam, not this list, is what decides whether a
# test can be COMMON at all.
function(rfx_test_sources)
    cmake_parse_arguments(ARG "" "" "COMMON;HOST;TARGET" ${ARGN})

    # A source named with no category ahead of it would be dropped from every
    # binary, and a test that is never compiled reads exactly like one that
    # passes. Fail the configure instead.
    if(ARG_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR
            "rfx_test_sources(): no category for ${ARG_UNPARSED_ARGUMENTS}. "
            "Every source goes under COMMON, HOST or TARGET.")
    endif()

    foreach(category IN LISTS rfx_test_categories)
        foreach(src IN LISTS ARG_${category})
            target_sources(${rfx_test_binary} PRIVATE
                "${CMAKE_CURRENT_SOURCE_DIR}/${src}")
        endforeach()
    endforeach()
endfunction()

add_subdirectory(unit)
add_subdirectory(mocks)
