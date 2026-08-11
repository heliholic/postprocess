/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This file is part of RFX Firmware.
 *
 * Copyright (C) 2026 Rotorflight Project.
 *
 * RFX Firmware is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the Free
 * Software Foundation, either version 3 of the License, or (at your option)
 * any later version.
 *
 * RFX Firmware is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program. If not, see <https://www.gnu.org/licenses/>.
 */

/// Cycle cost of core/modules/math/ against the matching libm float kernels,
/// via DWT CYCCNT. TARGET-only: the counter is a Cortex-M debug block, and
/// the on-target image only fits on H743 (shared FLASH/BULK pool).
///
/// Timing technique adapted from Rotorflight's maths_bench suite
/// (common/bench.c): each call is timed with an AAPCS hard-float clobber
/// list around `blx`, averaged over sixteen repeats, then over a sweep of
/// the function's documented domain. Pass/fail is an upper bound per entry
/// plus the requirement that each approximation stay cheaper than its libm
/// counterpart. Ceilings are the H743 debug-image counts plus 10%,
/// rounded up to the nearest 5.

#include "core/common/core.h"
#include "core/common/system.h"
#include "core/modules/math/math.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include <CppUTest/TestHarness.h>

namespace {

constexpr u32 iterations = 256U;

using TargetFn = float (*)(float);

struct Entry {
    const char *name;
    TargetFn fn;
    float x0;
    float x1;
    u32 maxCycles;
    u32 cycles;
};

float sincosFast(float x)
{
    return sincos_fast(x).sin;
}

float sincosApprox(float x)
{
    return sincos_approx(x).sin;
}

float powApproxPi(float x)
{
    return pow_approx(x, M_PIf);
}

float powfPi(float x)
{
    return powf(x, M_PIf);
}

float atan2ApproxX(float x)
{
    return atan2_approx(0.5f, x);
}

float atan2fX(float x)
{
    return atan2f(0.5f, x);
}

/*
 * AAPCS hard-float caller-saved set for an unknown float(float) callee.
 * Keeps the measured delta from absorbing work the compiler moved across
 * the timed call.
 */
#define BL_CLOBBERS                                                                    \
    "memory", "cc", "r0", "r1", "r2", "r3", "r12", "lr", "s1", "s2", "s3", "s4", "s5", \
        "s6", "s7", "s8", "s9", "s10", "s11", "s12", "s13", "s14", "s15"

__attribute__((optimize("O2")))
__attribute__((noinline))
float timedCall(TargetFn func, float x, u32 *outCycles)
{
    u32 dt = 0U;
    u32 t0 = 0U;
    u32 t1 = 0U;

    register float s0 asm("s0");

    for (u32 i = 0U; i < 16U; i++) {
        s0 = x;
        __asm__ __volatile__(
            "ldr %[t0], [%[cc]]\n\t"
            "blx %[fn]\n\t"
            "ldr %[t1], [%[cc]]\n\t"
            : [t0] "=&r"(t0), [t1] "=&r"(t1), [s0] "+t"(s0)
            : [cc] "r"(&DWT->CYCCNT), [fn] "r"(func)
            : BL_CLOBBERS);
        dt += t1 - t0;
    }

    *outCycles = dt >> 4;
    return s0;
}

void enableCycleCounter()
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    ITM->LAR = 0xC5ACCE55U;
    DWT->CYCCNT = 0U;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

float sample(float x0, float x1, u32 k, u32 n)
{
    const float t = static_cast<float>(k) / static_cast<float>(n - 1U);
    return x0 + t * (x1 - x0);
}

u32 measure(TargetFn fn, float x0, float x1)
{
    u32 total = 0U;
    u32 dt = 0U;

    for (u32 k = 0U; k < iterations; k++) {
        const float x = sample(x0, x1, k, iterations);
        (void)timedCall(fn, x, &dt);
        total += dt;
    }

    return total / iterations;
}

/*
 * modules/math kernels and the matching libm float entries. Ceilings are for
 * H743 only — the on-target image does not fit on the smaller parts.
 */
Entry entries[] = {
    // name             fn              x0         x1        max   cycles
    {"sinf",            sinf,           -M_2PIf,   M_2PIf,   145U, 0U},
    {"cosf",            cosf,           -M_2PIf,   M_2PIf,   145U, 0U},
    {"tanf",            tanf,           -1.4f,     1.4f,     145U, 0U},

    {"sin_fast",        sin_fast,       -M_PI_4f,  M_PI_4f,   45U, 0U},
    {"cos_fast",        cos_fast,       -M_PI_4f,  M_PI_4f,   45U, 0U},
    {"tan_fast",        tan_fast,       -M_PI_4f,  M_PI_4f,   90U, 0U},
    {"sincos_fast",     sincosFast,     -M_PI_4f,  M_PI_4f,   85U, 0U},

    {"sin_approx",      sin_approx,     -M_2PIf,   M_2PIf,    50U, 0U},
    {"cos_approx",      cos_approx,     -M_2PIf,   M_2PIf,    50U, 0U},
    {"tan_approx",      tan_approx,     -1.4f,     1.4f,      80U, 0U},
    {"tan_approx2",     tan_approx2,    -1.4f,     1.4f,      80U, 0U},
    {"sincos_approx",   sincosApprox,   -M_2PIf,   M_2PIf,    85U, 0U},

    {"asinf",           asinf,          -1.0f,     1.0f,     170U, 0U},
    {"acosf",           acosf,          -1.0f,     1.0f,     155U, 0U},
    {"asin_approx",     asin_approx,    -1.0f,     1.0f,     125U, 0U},
    {"acos_approx",     acos_approx,    -1.0f,     1.0f,     125U, 0U},

    {"atan2f*",         atan2fX,        -1.0f,     1.0f,     200U, 0U},
    {"atan2_approx*",   atan2ApproxX,   -1.0f,     1.0f,     145U, 0U},

    {"logf",            logf,           0.001f,    1000.0f,  145U, 0U},
    {"log_approx",      log_approx,     0.001f,    1000.0f,   70U, 0U},

    {"expf",            expf,           -10.0f,    10.0f,    160U, 0U},
    {"exp_approx",      exp_approx,     -10.0f,    10.0f,     75U, 0U},

    {"powf*",           powfPi,         0.001f,    10.0f,    480U, 0U},
    {"pow_approx*",     powApproxPi,    0.001f,    10.0f,    155U, 0U},
};

u32 findCycles(const char *name)
{
    for (Entry &e : entries) {
        if (std::strcmp(e.name, name) == 0) {
            return e.cycles;
        }
    }
    return 0U;
}

void runBench()
{
    for (Entry &e : entries) {
        e.cycles = measure(e.fn, e.x0, e.x1);
    }
}

void printBench()
{
    std::printf("\n    %-16s %8s %8s\n\n", "Function", "Cycles", "Max");
    for (const Entry &e : entries) {
        std::printf("    %-16s %8lu %8lu\n", e.name,
            static_cast<unsigned long>(e.cycles),
            static_cast<unsigned long>(e.maxCycles));
    }
    std::printf("\n");
}

bool benchReady = false;

} // namespace

TEST_GROUP(MathSpeed)
{
    void setup()
    {
        /* One sweep for the whole group: the counters are stable and the
         * printout is the artefact a human reads. */
        if (!benchReady) {
            enableCycleCounter();
            runBench();
            printBench();
            benchReady = true;
        }
    }
};

TEST(MathSpeed, EachKernelStaysUnderItsCeiling)
{
    for (const Entry &e : entries) {
        if (e.cycles > e.maxCycles) {
            std::printf("%s: %lu cycles > ceiling %lu\n", e.name,
                static_cast<unsigned long>(e.cycles),
                static_cast<unsigned long>(e.maxCycles));
        }
        CHECK_TRUE(e.cycles <= e.maxCycles);
    }
}

TEST(MathSpeed, ApproximationsBeatLibm)
{
    CHECK_TRUE(findCycles("sin_fast") < findCycles("sinf"));
    CHECK_TRUE(findCycles("cos_fast") < findCycles("cosf"));
    CHECK_TRUE(findCycles("tan_fast") < findCycles("tanf"));
    CHECK_TRUE(findCycles("sincos_fast") < findCycles("sinf") + findCycles("cosf"));

    CHECK_TRUE(findCycles("sin_approx") < findCycles("sinf"));
    CHECK_TRUE(findCycles("cos_approx") < findCycles("cosf"));
    CHECK_TRUE(findCycles("tan_approx") < findCycles("tanf"));
    CHECK_TRUE(findCycles("tan_approx2") < findCycles("tanf"));
    CHECK_TRUE(findCycles("sincos_approx") < findCycles("sinf") + findCycles("cosf"));

    CHECK_TRUE(findCycles("asin_approx") < findCycles("asinf"));
    CHECK_TRUE(findCycles("acos_approx") < findCycles("acosf"));
    CHECK_TRUE(findCycles("atan2_approx*") < findCycles("atan2f*"));

    CHECK_TRUE(findCycles("log_approx") < findCycles("logf"));
    CHECK_TRUE(findCycles("exp_approx") < findCycles("expf"));
    CHECK_TRUE(findCycles("pow_approx*") < findCycles("powf*"));
}
