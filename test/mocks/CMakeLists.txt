# Test doubles and fixtures shared across unit tests.
#
# A fake standing in for hardware belongs under HOST: the on-target image links
# the real driver in its place, which is what lets the test above it be COMMON.
# CppUTestExt's MockSupport is available where a hand-written fake will not do,
# and is linked into the host binary only.
#
# rfx_test_sources(
#     HOST
#         fake_foo.cpp
# )
