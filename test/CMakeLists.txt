# Host unit tests (RFX_BUILD_TESTS) and on-target tests (RFX_BUILD_TARGET_TESTS)
# share one fetched GoogleTest. Never both at once — see RFXOptions.cmake.
#
# Both binaries link rfx::helios but not rfx::main: each brings its own
# main() (GoogleTest's for the host, test/target/main.cpp for the target),
# so neither collides with the other's.

include(FetchContent)

if(RFX_BUILD_TARGET_TESTS)
    # No pthreads and no gmock on bare metal for the Phase 0 spike: reduces
    # what has to cross-compile successfully while that's still unproven.
    set(gtest_disable_pthreads ON CACHE BOOL "" FORCE)
    set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)

    # No filesystem either: GoogleTest's own temp-file/XML-report paths don't
    # exist under --specs=nosys.specs. This is GoogleTest's own documented
    # switch for exactly this case (gtest-port.h) — it must reach both
    # gtest's own compilation below and anything that includes
    # <gtest/gtest.h>, so it's set directory-wide rather than per-target.
    #
    # newlib still needs to declare fileno()/fdopen() regardless:
    # gtest-port.h defines wrappers around them unconditionally ("must always
    # be available... to detect if a pipe points to a terminal"), so
    # GTEST_HAS_FILE_SYSTEM alone doesn't stop them compiling. -std=c++20
    # (not gnu++20) sets __STRICT_ANSI__, which newlib's sys/features.h reads
    # as "hide anything past strict ISO C" unless a POSIX feature-test macro
    # says otherwise. _DEFAULT_SOURCE is that macro.
    add_compile_definitions(
        GTEST_HAS_FILE_SYSTEM=0
        _DEFAULT_SOURCE
    )
endif()

FetchContent_Declare(googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG        v1.15.2
    GIT_SHALLOW    TRUE
    FIND_PACKAGE_ARGS NAMES GTest
)
FetchContent_MakeAvailable(googletest)

if(RFX_BUILD_TESTS)
    add_executable(rfx_tests)
    add_subdirectory(unit)
    add_subdirectory(mocks)

    target_include_directories(rfx_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(rfx_tests PRIVATE rfx::helios GTest::gtest_main GTest::gmock)
    rfx_apply_warnings(rfx_tests)

    include(GoogleTest)
    gtest_discover_tests(rfx_tests)
endif()

if(RFX_BUILD_TARGET_TESTS)
    add_subdirectory(target)
endif()
