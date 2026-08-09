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

/// The trig/exp/log approximations track libm closely enough for control use,
/// each within the range its own doc comment promises, and the clamp helpers
/// give exactly the value their definition promises. Declared in
/// core/modules/math/math.h.
///
/// Reference values are libm's float overloads (sinf(), atan2f(), ...):
/// correctly rounded to within +/-1 ULP, which is precise enough to measure
/// an approximation whose own error is orders of magnitude larger.

#include "core/modules/math/math.h"

#include <cmath>

#include <CppUTest/TestHarness.h>

namespace {

float maxAbsError(float got, float want, float prevMax)
{
    const float err = fabsf(got - want);
    return (err > prevMax) ? err : prevMax;
}

float maxRelError(float got, float want, float prevMax)
{
    const float err = fabsf(got - want) / fmaxf(fabsf(want), 1.0f);
    return (err > prevMax) ? err : prevMax;
}

} // namespace

TEST_GROUP(Math){};

TEST(Math, FastSinCosTanTrackLibmWithinQuarterTurn)
{
    float sinErr = 0.0f, cosErr = 0.0f, tanErr = 0.0f;
    for (float a = -M_PI_4f; a <= M_PI_4f; a += 1e-4f) {
        sinErr = maxAbsError(sin_fast(a), sinf(a), sinErr);
        cosErr = maxAbsError(cos_fast(a), cosf(a), cosErr);
        tanErr = maxAbsError(tan_fast(a), tanf(a), tanErr);
    }
    CHECK(sinErr < 1e-6f);
    CHECK(cosErr < 1e-6f);
    CHECK(tanErr < 2e-6f);
}

TEST(Math, SincosFastMatchesSinFastCosFast)
{
    const sincosf_t sc = sincos_fast(0.3f);
    CHECK(sc.sin == sin_fast(0.3f));
    CHECK(sc.cos == cos_fast(0.3f));
}

TEST(Math, ApproxSinCosTrackLibmOverManyTurns)
{
    float sinErr = 0.0f, cosErr = 0.0f;
    for (float a = -10.0f * M_PIf; a < 10.0f * M_PIf; a += M_PIf / 300.0f) {
        sinErr = maxAbsError(sin_approx(a), sinf(a), sinErr);
        cosErr = maxAbsError(cos_approx(a), cosf(a), cosErr);
    }
    CHECK(sinErr < 4e-6f);
    CHECK(cosErr < 4e-6f);
}

TEST(Math, ApproxTanTracksLibmAcrossTheFoldedRange)
{
    float tan1Err = 0.0f, tan2Err = 0.0f;
    for (float a = -1.4f; a <= 1.4f; a += M_PIf / 800.0f) {
        const float ref = tanf(a);
        if (!std::isfinite(ref) || fabsf(ref) > 1e3f) {
            continue;
        }
        tan1Err = maxAbsError(tan_approx(a), ref, tan1Err);
        tan2Err = maxAbsError(tan_approx2(a), ref, tan2Err);
    }
    CHECK(tan1Err < 3e-5f);
    CHECK(tan2Err < 3e-5f);
}

TEST(Math, SincosApproxMatchesSinApproxCosApprox)
{
    const sincosf_t sc = sincos_approx(5.0f);
    CHECK(sc.sin == sin_approx(5.0f));
    CHECK(sc.cos == cos_approx(5.0f));
}

TEST(Math, AsinAcosApproxTrackLibmAndSumToHalfPi)
{
    float asinErr = 0.0f, acosErr = 0.0f;
    for (float x = -1.0f; x <= 1.0f; x += 1e-3f) {
        asinErr = maxAbsError(asin_approx(x), asinf(x), asinErr);
        acosErr = maxAbsError(acos_approx(x), acosf(x), acosErr);
        CHECK(fabsf((asin_approx(x) + acos_approx(x)) - M_PI2f) < 1e-6f);
    }
    CHECK(asinErr < 2e-4f);
    CHECK(acosErr < 2e-4f);
}

TEST(Math, Atan2ApproxTracksLibm)
{
    float err = 0.0f;
    for (float x = -1.0f; x <= 1.0f; x += 0.02f) {
        for (float y = -1.0f; y <= 1.0f; y += 0.02f) {
            if (x == 0.0f && y == 0.0f) {
                continue;
            }
            err = maxAbsError(atan2_approx(y, x), atan2f(y, x), err);
        }
    }
    CHECK(err < 2e-6f);
}

TEST(Math, ExpApproxTracksLibm)
{
    float err = 0.0f;
    for (float x = -6.0f; x <= 6.0f; x += 0.04f) {
        err = maxRelError(exp_approx(x), expf(x), err);
    }
    CHECK(err < 2e-4f);
}

TEST(Math, LogApproxTracksLibm)
{
    float err = 0.0f;
    for (float x = 1e-3f; x <= 1000.0f; x *= 1.02f) {
        err = maxRelError(log_approx(x), logf(x), err);
    }
    CHECK(err < 2e-4f);
}

TEST(Math, PowApproxTracksLibm)
{
    float err = 0.0f;
    for (float a = 0.25f; a <= 8.0f; a *= 1.06f) {
        for (float b = -2.5f; b <= 2.5f; b += 0.15f) {
            const float ref = powf(a, b);
            if (!std::isfinite(ref) || fabsf(ref) > 1e4f) {
                continue;
            }
            err = maxRelError(pow_approx(a, b), ref, err);
        }
    }
    CHECK(err < 5e-4f);
}

TEST(Math, ConstrainClampsToRange)
{
    LONGS_EQUAL(5, constrain(1, 5, 10));
    LONGS_EQUAL(10, constrain(20, 5, 10));
    LONGS_EQUAL(7, constrain(7, 5, 10));

    CHECK(fabsf(constrainf(1.0f, 5.0f, 10.0f) - 5.0f) < 1e-6f);
    CHECK(fabsf(constrainf(20.0f, 5.0f, 10.0f) - 10.0f) < 1e-6f);
}

TEST(Math, SlewLimitCapsStepSize)
{
    CHECK(fabsf(slewLimit(0.0f, 10.0f, 1.0f) - 1.0f) < 1e-6f);
    CHECK(fabsf(slewLimit(0.0f, -10.0f, 1.0f) - (-1.0f)) < 1e-6f);
    CHECK(fabsf(slewLimit(0.0f, 0.5f, 1.0f) - 0.5f) < 1e-6f);
}
