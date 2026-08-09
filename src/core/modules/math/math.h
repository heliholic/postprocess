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

#pragma once

/// Fast approximations for the transcendental functions flight control calls
/// every loop tick, plus the small numeric helpers (clamping, slewing) that
/// core and helios build control loops out of.
///
/// Three trig tiers, by what the caller already knows about its argument:
///
///   sin_fast() / cos_fast() / tan_fast() / sincos_fast()
///     No range reduction. Valid only for |x| <= pi/4; cheapest.
///   sin_approx() / cos_approx() / sincos_approx() / tan_approx()
///     Quadrant reduction then the same polynomials. Valid for any x.
///   tan_approx2()
///     Alternative full-range tan() as a single rational polynomial, no
///     division by a near-zero cosine.
///
/// exp_approx()/log_approx()/pow_approx() trade the same argument-reduction
/// cost for a bit-trick float decomposition.
///
/// Ported from Rotorflight's common/maths.c. exp_approx() and log_approx()
/// are themselves ported from Jacques-Henri Jourdan's SIMD-math-prims
/// (MIT-licensed); see the attribution above their definitions in math.c.
///
/// Pure C, no hardware dependency, so it reaches host and target builds alike.
///
/// C linkage at file scope, so helios (C++) and core (C) share one
/// declaration.

#include <stdint.h>
#include <math.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Floating point constants
 */

#define M_PIf           3.14159265358979323846f    //  pi
#define M_PI2f          1.57079632679489661923f    //  pi/2
#define M_PI_2f         1.57079632679489661923f    //  pi/2
#define M_PI_4f         0.78539816339744830962f    //  pi/4
#define M_PI_8f         0.39269908169872415481f    //  pi/8
#define M_2PIf          6.28318530717958647693f    //  2*pi
#define M_1_2PIf        0.15915494309189533577f    //  1/(2*pi)
#define M_2_PIf         0.63661977236758134308f    //  2/pi

/*
 * Fast transcendental approximations
 */

/// sin(x) and cos(x) together, one struct return.
typedef struct {
    float sin;
    float cos;
} sincosf_t;

/// libm-backed sincosf_t, for call sites that want the exact pair without
/// picking between sin_approx()/cos_approx() and their fast counterparts.
static inline sincosf_t sinfcosf(float x) { return (sincosf_t){ sinf(x), cosf(x) }; }

float sin_fast(float x);
float cos_fast(float x);
float tan_fast(float x);
sincosf_t sincos_fast(float x);

float sin_approx(float x);
float cos_approx(float x);
float tan_approx(float x);
float tan_approx2(float x);
sincosf_t sincos_approx(float x);

float asin_approx(float x);
float acos_approx(float x);
float atan2_approx(float y, float x);

float exp_approx(float val);
float log_approx(float val);
float pow_approx(float a, float b);

/*
 * Basic math macros
 */

#ifndef sq
#define sq(x) POWER2(x)
#endif

#ifndef sqf
#define sqf(x) POWER2((float)(x))
#endif

#define POWER2(x) \
  __extension__ ({ \
    __typeof__ (x) _x = (x); \
    _x * _x; })

#define POWER3(x) \
  __extension__ ({ \
    __typeof__ (x) _x = (x); \
    _x * _x * _x; })

#define POWER4(x) \
  __extension__ ({ \
    __typeof__ (x) _x = (x); \
    _x * _x * _x * _x; })

#define POWER5(x) \
  __extension__ ({ \
    __typeof__ (x) _x = (x); \
    _x * _x * _x * _x * _x; })

#define POWER6(x) \
  __extension__ ({ \
    __typeof__ (x) _x = (x); \
    _x * _x * _x * _x * _x * _x; })

#define MIN(a,b) \
  __extension__ ({ \
    __typeof__ (a) _a = (a); \
    __typeof__ (b) _b = (b); \
    _a < _b ? _a : _b; })

#define MAX(a,b) \
  __extension__ ({ \
    __typeof__ (a) _a = (a); \
    __typeof__ (b) _b = (b); \
    _a > _b ? _a : _b; })

#define ABS(x) \
  __extension__ ({ \
    __typeof__ (x) _x = (x); \
    _x > 0 ? _x : -_x; })

#define SIGN(x) \
  __extension__ ({ __typeof__ (x) _x = (x); \
  (_x > 0) - (_x < 0); })


/*
 * Basic math operations
 */

static inline int constrain(int value, int low, int high)
{
    if (value < low)
        return low;
    else if (value > high)
        return high;
    else
        return value;
}

static inline float constrainf(float value, float low, float high)
{
    if (value < low)
        return low;
    else if (value > high)
        return high;
    else
        return value;
}

static inline int limit(int value, int limit)
{
    if (value < -limit)
        return -limit;
    else if (value > limit)
        return limit;
    else
        return value;
}

static inline float limitf(float value, float limit)
{
    if (value < -limit)
        return -limit;
    else if (value > limit)
        return limit;
    else
        return value;
}

static inline int scaleRange(int src, int srcFrom, int srcTo, int dstFrom, int dstTo)
{
    const int srcRange = srcTo - srcFrom;
    const int dstRange = dstTo - dstFrom;
    return ((src - srcFrom) * dstRange) / srcRange + dstFrom;
}

static inline float scaleRangef(float src, float srcFrom, float srcTo, float dstFrom, float dstTo)
{
    const float srcRange = srcTo - srcFrom;
    const float dstRange = dstTo - dstFrom;
    return ((src - srcFrom) * dstRange) / srcRange + dstFrom;
}

static inline float slewLimit(float current, float target, float rate)
{
    if (rate > 0) {
        if (target > current + rate)
            return current + rate;
        if (target < current - rate)
            return current - rate;
    }
    return target;
}

static inline float slewUpLimit(float current, float target, float rate)
{
    if (rate > 0) {
        if (target > current + rate)
            return current + rate;
    }
    return target;
}

static inline float slewDownLimit(float current, float target, float rate)
{
    if (rate > 0) {
        if (target < current - rate)
            return current - rate;
    }
    return target;
}

static inline float slewUpDownLimit(float current, float target, float uprate, float downrate)
{
    if (uprate > 0 && target > current + uprate) {
        return current + uprate;
    }
    if (downrate > 0 && target < current - downrate) {
        return current - downrate;
    }
    return target;
}

static inline int32_t applyDeadband(const int32_t value, const int32_t deadband)
{
    if (value > deadband)
        return value - deadband;
    else if (value < -deadband)
        return value + deadband;
    return 0;
}

static inline float fapplyDeadband(const float value, const float deadband)
{
    if (value > deadband)
        return value - deadband;
    else if (value < -deadband)
        return value + deadband;
    return 0;
}

static inline float transition(const float src, const float srcMin, const float srcMax,
                               const float dstMin, const float dstMax)
{
    if (src > srcMax)
        return dstMax;
    else if (src < srcMin)
        return dstMin;

    return scaleRangef(src, srcMin, srcMax, dstMin, dstMax);
}

#ifdef __cplusplus
}
#endif
