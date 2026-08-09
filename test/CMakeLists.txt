# Host unit tests (RFX_BUILD_TESTS) and on-target tests (RFX_BUILD_TARGET_TESTS)
# share one fetched CppUTest. Never both at once — see RFXOptions.cmake.
#
# One framework for both, so a curated subset of test/unit/*.cpp can be
# compiled into the target image as well as the host binary. CppUTest suits the
# on-target side, which is size-bound: it formats through its own SimpleString
# and printf, linking no part of libstdc++'s <iostream> and locale machinery.
# See docs/on-target-tests.md.
#
# Both binaries link rfx::helios but not rfx::main: each brings its own main()
# (test/main.cpp for the host, test/target/main.cpp for the target), so
# neither collides with the other's.

include(FetchContent)

if(RFX_BUILD_TARGET_TESTS)
    # CppUTestExt is the mocking extension, host-only for now (see
    # test/target/CMakeLists.txt) — nothing links it here, so don't build it.
    set(CPPUTEST_EXTENSIONS OFF CACHE BOOL "" FORCE)

    # Not also CPPUTEST_STD_CPP_LIB_DISABLED, tempting as that looks for a
    # freestanding image: it makes CppUTest define `new` as a macro before
    # libstdc++'s own headers see it, and <type_traits> — which
    # core/common/core.h needs — stops compiling. It would save little anyway,
    # since the C++ library CppUTest reaches for is <new> and <string>.

    # CppUTest probes the host for POSIX facilities it can use. Under a
    # bare-metal newlib these probes are compile-only — the toolchain file
    # sets CMAKE_TRY_COMPILE_TARGET_TYPE to STATIC_LIBRARY because the
    # cross-compiler cannot produce a runnable host executable — so a symbol
    # newlib merely *declares* would be detected as present and then fail at
    # link. check_cxx_symbol_exists() skips a probe whose result variable is
    # already cached, so answering them here is the supported way to say "not
    # on this platform".
    #
    # fork/kill/waitpid back CppUTest's run-each-test-in-its-own-process mode,
    # which has no meaning on a single-core image with no OS. gettimeofday is
    # genuinely absent: nothing implements _gettimeofday() here, so CppUTest
    # reports 0 ms per test rather than garbage.
    set(CPPUTEST_HAVE_FORK "" CACHE INTERNAL "no processes on bare metal")
    set(CPPUTEST_HAVE_KILL "" CACHE INTERNAL "no processes on bare metal")
    set(CPPUTEST_HAVE_WAITPID "" CACHE INTERNAL "no processes on bare metal")
    set(CPPUTEST_HAVE_GETTIMEOFDAY "" CACHE INTERNAL "no _gettimeofday() here")
    set(CPPUTEST_HAVE_PTHREAD_MUTEX_LOCK "" CACHE INTERNAL "no pthreads on bare metal")

    # CppUTest also runs find_package(Threads), which probes by *linking* a
    # test program — and STATIC_LIBRARY try-compiles never link, so every
    # library name it tries reads back as present. It settles on the first,
    # `pthreads`, and the image then fails to link with `cannot find
    # -lpthreads`. Pre-answering FindThreads's own cache variables is the only
    # seam it offers; nothing in this image is threaded regardless.
    set(CMAKE_HAVE_PTHREADS_CREATE "" CACHE INTERNAL "no pthreads on bare metal")
    set(CMAKE_HAVE_PTHREAD_CREATE "" CACHE INTERNAL "no pthreads on bare metal")
endif()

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

if(RFX_BUILD_TESTS)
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
endif()

# Before unit/ below, which adds sources to whichever binary now exists.
if(RFX_BUILD_TARGET_TESTS)
    add_subdirectory(target)
endif()

# Which binary this build populates, and which categories of test it can run.
# Exactly one of the two is ever configured — see RFXOptions.cmake.
if(RFX_BUILD_TESTS)
    set(rfx_test_binary rfx_tests)
    set(rfx_test_categories COMMON HOST)
else()
    set(rfx_test_binary rfx_target_tests)
    set(rfx_test_categories COMMON TARGET)
endif()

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
