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

#include <math.h>

#include "core/common/core.h"
#include "core/modules/math/math.h"

/*
 * Fast exp()/log()/pow() approximations. Bit-trick float decomposition,
 * no argument reduction loop.
 *
 * exp_approx() and log_approx() are ported from
 * Jacques-Henri Jourdan's SIMD-math-prims:
 * MIT License, Copyright (c) 2015 Jacques-Henri Jourdan <jourgun@gmail.com>
 * https://github.com/jhjourdan/SIMD-math-prims/blob/master/simd_math_prims.h
 */

FAST_CODE float exp_approx(float x)
{
    const float c1 = 12102203.1615614f;
    const float c2 = 1065353216.0f;
    const float c3 = 2139095040.0f;

    union { int32_t i; float f; } xu, xv;

    float a = c1 * x + c2;
    float b = (a < c3) ? a : c3;
    int32_t c = (int32_t)((b > 0.0f) ? b : 0.0f);

    xu.i = (c & 0x7F800000);
    xv.i = (c & 0x007FFFFF) | 0x3F800000;

    float y = xu.f * (0.509871020343597804469416f +
              xv.f * (0.312146713032169896138863f +
              xv.f * (0.166617139319965966118107f +
              xv.f * (-2.19061993049215080032874e-3f +
              xv.f * (1.3555747234758484073940937e-2f)))));

    return y;
}

FAST_CODE float log_approx(float x)
{
    /* 89.970756366f = 127 * log(2) - constant term of polynomial */
    const float c1 = -89.970756366f;

    union { float f; int32_t i; } xu = { .f = x };

    float cst = (x > 0) ? c1 : -(float)INFINITY;
    float exponent = (float)(xu.i >> 23);
    xu.i = (xu.i & 0x007FFFFF) | 0x3F800000;

    float y = xu.f * (3.529304993f +
              xu.f * (-2.461222105f +
              xu.f * (1.130626167f +
              xu.f * (-0.288739945f +
              xu.f * (3.110401639e-2f))))) +
              (cst + 0.69314718055995f * exponent);

    return y;
}

FAST_CODE float pow_approx(float a, float b)
{
    return exp_approx(b * log_approx(a));
}
