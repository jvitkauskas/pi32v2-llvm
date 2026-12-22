// sqrtf with the CPU's CORDIC instruction (pi32v2_copex.h) where there is one: its root is off by a unit or two of
// the last place, which the remainder puts right, so the result is the correctly rounded one.
//
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#ifdef __PI32V2_COPEX__

#include "fdlibm.h"
#include <pi32v2_copex.h>

float
sqrtf(float x)
{
    union { float f; __int32_t i; __uint32_t u; } v = { x };
    __int32_t e = v.i >> 23, r, rem;

    if (v.u - 0x00800000u >= 0x7f000000u) { // not a positive normal number
        if (v.u << 1 == 0 || (v.u & 0x7fffffff) > 0x7f800000 || v.u == 0x7f800000)
            return x + x; // a zero, a NaN, infinity
        if (v.i < 0)
            return __math_invalidf(x);
        e = __builtin_clz(v.u) - 8; // subnormal
        v.u <<= e;
        e = 1 - e;
    }
    __int32_t odd = e & 1; // of the biased exponent: x is 2^even times 1 to 2, else 2 to 4
    v.u = (v.u & 0x7fffff) | (128 - odd) << 23;
    __uint32_t m = (v.u & 0x7fffff) | 0x800000;

    // r = sqrt(m 2^(24 - odd)), a 24-bit integer; r^2 - r < the square <= r^2 + r for the nearest one. The square
    // and r^2 agree in all but the low 28 bits or so, so their low words are enough for the remainder.
    r = (__int32_t)(__COPEX1(COPEX_SQRT, v.f).__f[0] * (1.207497067f * 0x1p23f));
    rem = (__int32_t)((m << 23 << !odd) - (__uint32_t)r * (__uint32_t)r);
    while (rem > r)
        rem -= 2 * r++ + 1;
    while (rem <= -r)
        rem += 2 * r-- - 1;

    v.u = ((__uint32_t)((e + odd) / 2 + 62) << 23) + (__uint32_t)r; // (r has the implicit bit)
    return v.f;
}

_MATH_ALIAS_f_f(sqrt)

#else
#include "../../math/sf_sqrt.c"
#endif
