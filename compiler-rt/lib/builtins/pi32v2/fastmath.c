//===-- fastmath.c - Approximate float functions by copex -----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// What the compiler calls for sinf, expf, ... where the code allows approximate
// functions (-fapprox-func, -ffast-math; PI32V2FastMath.cpp) and the CPU has
// the CORDIC instruction. They take every argument, infinities and NaNs too;
// the last few bits of the result are what is given up: about 1e-6 of it, for a
// sine or cosine near one of its other zeros 2e-7 absolute.
//
// Each function is an object of its own: compiled once for every L_NAME below,
// with -mcpu=ac791n.
//
//===----------------------------------------------------------------------===//

#include <pi32v2_copex.h>

typedef union {
  float f;
  unsigned u;
} bits;

#define ALWAYS static inline __attribute__((always_inline, unused))
#define UNLIKELY(x) __builtin_expect(!!(x), 0)
#define INF __builtin_inff()
#define NAN __builtin_nanf("")
#define PI 3.14159265f
#define INV_PI 0.318309886f

ALWAYS unsigned raw(float x) { return ((bits){.f = x}).u; }
ALWAYS float flt(unsigned u) { return ((bits){.u = u}).f; }
ALWAYS unsigned magnitude(float x) { return raw(x) & 0x7fffffff; }

// x 2^n, the result an ordinary number
ALWAYS float scale(float x, int n) { return flt(raw(x) + ((unsigned)n << 23)); }

// |x| 2^64 of a small x given as magnitude(x), subnormal ones too (which the
// FPU does not take for what they are)
ALWAYS float up(unsigned a) {
  if (a >= 0x00800000)
    return scale(flt(a), 64);
  return a ? scale((float)a, 64 - 149) : 0;
}

ALWAYS float copex_e(float x) { return __COPEX1(COPEX_EXP, x).__f[0]; }

ALWAYS float exp_(float x) {
  if (__builtin_expect(__builtin_fabsf(x) < 31.5f, 1))
    return copex_e(x);
  if (x >= 88.7228317f)
    return INF;
  if (x < -87.3365479f)
    return 0;
  if (x != x)
    return x;
  int n = (int)(x * 1.44269504f);
  float k = (float)n;
  return scale(copex_e(x - k * 0x1.62ep-1f - k * 0x1.0bfbe8p-15f), n);
}

ALWAYS float log_(float x) {
  float d = x - 1;
  if (UNLIKELY(__builtin_fabsf(d) <
               0.25f)) { // the instruction's error is absolute
    float s = d / (x + 1), z = s * s;
    return s * (2 + z * (0.666666667f + z * (0.4f + z * 0.285714286f)));
  }
  unsigned u = raw(x);
  if (__builtin_expect(u - 0x1f800000 < 0x3f000000, 1)) // 2^-64 to 2^62
    return __COPEX1(COPEX_LOG, x).__f[0];
  if (u << 1 == 0)
    return -INF;
  if (u >= 0x7f800000)
    return u == 0x7f800000 ? x : NAN;
  if (u >= 0x3f800000)
    return __COPEX1(COPEX_LOG, scale(x, -96)).__f[0] + 66.5421294f;
  if (u < 0x00800000) // subnormal
    return __COPEX1(COPEX_LOG, (float)u).__f[0] - 103.278931f;
  return __COPEX1(COPEX_LOG, scale(x, 64)).__f[0] - 44.3614196f;
}

#ifdef L_sinf
float __copex_sinf(float x) {
  unsigned a = magnitude(x);
  if (UNLIKELY(a < 0x3e800000)) { // the instruction's error is absolute
    float z = x * x;
    return x * (1 + z * (z * 0.00833333333f - 0.166666667f));
  }
  if (UNLIKELY(a >= 0x7f800000))
    return NAN;
  return __COPEX1(COPEX_COS_SIN, x * INV_PI).__f[1];
}
#endif

#ifdef L_cosf
float __copex_cosf(float x) {
  if (UNLIKELY(magnitude(x) >= 0x7f800000))
    return NAN;
  return __COPEX1(COPEX_COS_SIN, x * INV_PI).__f[0];
}
#endif

#ifdef L_tanf
float __copex_tanf(float x) {
  unsigned a = magnitude(x);
  if (UNLIKELY(a < 0x3e000000)) {
    float z = x * x;
    return x + x * z * (z * 0.133333333f + 0.333333333f);
  }
  if (UNLIKELY(a >= 0x7f800000))
    return NAN;
  __copex_pair r = __COPEX1(COPEX_COS_SIN, x * INV_PI);
  return r.__f[1] / r.__f[0];
}
#endif

#ifdef L_expf
float __copex_expf(float x) { return exp_(x); }
#endif

#ifdef L_exp2f
float __copex_exp2f(float x) {
  if (UNLIKELY(!(x < 128)))
    return x != x ? x : INF;
  if (UNLIKELY(x < -126))
    return 0;
  int n = (int)x;
  return scale(copex_e((x - (float)n) * 0.693147181f), n);
}
#endif

#ifdef L_exp10f
float __copex_exp10f(float x) {
  if (UNLIKELY(!(x < 38.5318375f)))
    return x != x ? x : INF;
  if (UNLIKELY(x < -37.9297791f))
    return 0;
  int n = (int)(x * 3.32192809f);
  float k = (float)n; // n log10(2) in two parts, the first one exact
  return scale(
      copex_e((x - k * 0x1.344p-2f - k * 0x1.3509f8p-18f) * 2.30258509f), n);
}
#endif

#ifdef L_logf
float __copex_logf(float x) { return log_(x); }
#endif

#ifdef L_log2f
float __copex_log2f(float x) { return log_(x) * 1.44269504f; }
#endif

#ifdef L_log10f
float __copex_log10f(float x) { return log_(x) * 0.434294482f; }
#endif

#ifdef L_powf
float __copex_powf(float x, float y) {
  unsigned sign = 0;
  if (UNLIKELY(raw(x) - 0x00800000 >= 0x7f000000 ||
               magnitude(y) >= 0x7f800000)) {
    if (y == 0 || x == 1)
      return 1;
    if (x != x || y != y)
      return NAN;
    if (raw(x) >> 31) {
      // an odd y keeps the sign, one with a fraction has no result
      if (__builtin_fabsf(y) < 0x1p24f) {
        int n = (int)y;
        if ((float)n == y)
          sign = (unsigned)n << 31;
        else if (x != 0 && x != -INF)
          return NAN;
      }
      x = -x;
    }
    if (x == 1) // (-1) to an infinite power too
      return flt(sign | 0x3f800000);
  }
  float r = exp_(y * log_(x));
  return flt(raw(r) | sign);
}
#endif

#ifdef L_tanhf
float __copex_tanhf(float x) {
  float a = __builtin_fabsf(x);
  if (UNLIKELY(a < 0.125f)) {
    float z = x * x;
    return x * (1 + z * (z * 0.133333333f - 0.333333333f));
  }
  if (UNLIKELY(!(a < 9)))
    return x != x ? x : __builtin_copysignf(1, x);
  return __builtin_copysignf(1 - 2 / (copex_e(a + a) + 1), x);
}
#endif

#ifdef L_sqrtf
float __copex_sqrtf(float x) {
  unsigned u = raw(x);
  if (UNLIKELY(u - 0x00800000 >= 0x7f000000)) {
    if (u << 1 == 0 || u == 0x7f800000)
      return x;
    if (u > 0x7f800000)
      return NAN;
    // subnormal: u 2^-149, that is 2u 2^-150
    return scale(__COPEX1(COPEX_SQRT, (float)(2 * u)).__f[0] * 1.207497067f,
                 -75);
  }
  return __COPEX1(COPEX_SQRT, x).__f[0] * 1.207497067f;
}
#endif

#ifdef L_hypotf
float __copex_hypotf(float x, float y) {
  unsigned a = magnitude(x), b = magnitude(y), t = a > b ? a : b;
  b = a > b ? b : a, a = t;                     // a >= b
  if (UNLIKELY(a - 0x01000000 >= 0x7d800000)) { // near an end of the range
    if (a >= 0x7f800000)
      return a == 0x7f800000 || b == 0x7f800000 ? INF : NAN;
    if (a == 0)
      return 0;
    if (a < 0x01000000)
      return __copex_hypotf(up(a), up(b)) * 0x1p-64f;
    return __copex_hypotf(flt(a) * 0.25f, flt(b) * 0.25f) * 4;
  }
  if (a - b >= 13u << 23) // the smaller one does not count
    return flt(a);
  return __COPEX(COPEX_HYPOT_ANGLE, flt(a), flt(b)).__f[0] * 0.607252935f;
}
#endif

#ifdef L_atan2f
// the angle of (x, y) with y much smaller than x > 0
ALWAYS float small(float q) {
  float z = q * q;
  return q * (1 + z * (z * 0.2f - 0.333333333f));
}
float __copex_atan2f(float y, float x) {
  unsigned a = magnitude(x), b = magnitude(y);
  int d = (int)(b >> 23) - (int)(a >> 23); // of the exponents
  if (UNLIKELY(a - 0x00800000 >= 0x7f000000 || b - 0x00800000 >= 0x7f000000)) {
    if (a > 0x7f800000 || b > 0x7f800000)
      return NAN;
    if (a == b && a) // both infinite, or equal and subnormal
      return __builtin_copysignf(raw(x) >> 31 ? 0.75f * PI : 0.25f * PI, y);
    if (b == 0 || a == 0x7f800000)
      return __builtin_copysignf(raw(x) >> 31 ? PI : 0, y);
    if (a == 0 || b == 0x7f800000)
      return __builtin_copysignf(0.5f * PI, y);
    if (d < 32 && d > -32) // one is subnormal and the other not far from it
      return __copex_atan2f(__builtin_copysignf(up(b), y),
                            __builtin_copysignf(up(a), x));
  }
  if (UNLIKELY(d < -4 && !(raw(x) >> 31)))
    return small(y / x);
  if (UNLIKELY(d > 31))
    return __builtin_copysignf(0.5f * PI, y);
  if (UNLIKELY(d < -31))
    return __builtin_copysignf(PI, y);
  return __COPEX(COPEX_HYPOT_ANGLE, x, y).__f[1] * PI;
}
#endif
