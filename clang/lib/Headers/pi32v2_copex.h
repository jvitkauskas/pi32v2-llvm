/*===---- pi32v2_copex.h - PI32V2 CORDIC functions -------------------------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * Fast approximate float functions for the AC791N: sine, exponential, logarithm
 * and others by its copex instruction (about 18 cycles for any of them), inline.
 * Both cores and interrupt handlers can use them at the same time.
 *
 * They are for DSP, not replacements of math.h's: the arguments and the results
 * are ordinary numbers (no NaN, no infinity), and each function says for which
 * arguments it is good and how good. "2e-7" is a relative error, "3e-7
 * absolute" is one of the value: small results have fewer good digits.
 *===-----------------------------------------------------------------------===*/

#ifndef __PI32V2_COPEX_H
#define __PI32V2_COPEX_H

#ifndef __PI32V2_COPEX__
#error "pi32v2_copex.h needs -mcpu=ac791n"
#endif

/* The instruction's modes. A pair is (even, odd) = (x, y); results (even, odd).
 * K = 1.6467603, H = 0.8281594. 15 and 31 are no operation (the result depends
 * on the instructions before). */
enum {
  /* 2^24 is 1 in x, 2^29 is 1 in a result */
  COPEX_FIX_COS_SIN = 0,    /* cos(pi x), sin(pi x) */
  COPEX_FIX_ANGLE = 1,      /* atan2(y, x) / pi */
  COPEX_FIX_HYPOT = 2,      /* K sqrt(x^2 + y^2) as (mantissa, fraction bits) */
  COPEX_FIX_COSH_SINH = 3,  /* cosh(x), sinh(x), |x| up to 1.11 */
  COPEX_FIX_ATANH = 4,      /* atanh(y / x), |y / x| up to 0.8 */
  COPEX_FIX_HYPOT_H = 5,    /* H sqrt(x^2 - y^2) as (mantissa, fraction bits) */
  COPEX_FIX_EXP = 6,        /* exp(x) as (mantissa, fraction bits) */
  COPEX_FIX_LOG = 7,        /* ln(x / 2^y), 2^24 is 1; x an integer */
  COPEX_FIX_SQRT = 8,       /* H sqrt(x / 2^y) as (mantissa, fraction bits) */
  COPEX_FIX_MUL = 9,        /* x y as (mantissa, fraction bits) */
  COPEX_FIX_DIV = 10,       /* y / x as (mantissa, fraction bits) */
  COPEX_FTOI = 13,          /* float x to int, floor(x + 0.5), saturated; y */
  COPEX_ITOF = 14,          /* int x to float, toward 0; y */
  COPEX_COS_SIN = 16,       /* cos(pi x), sin(pi x) */
  COPEX_HYPOT_ANGLE = 17,   /* K sqrt(x^2 + y^2), atan2(y, x) / pi */
  COPEX_COSH_SINH = 19,     /* cosh(x), sinh(x), |x| up to 1.11 */
  COPEX_HYPOT_H_ATANH = 21, /* H sqrt(x^2 - y^2), atanh(y / x) */
  COPEX_EXP = 22,           /* exp(x), |x| < 31.99 */
  COPEX_LOG = 23,           /* ln(x), x from 2^-65 to 2^63 */
  COPEX_SQRT = 24           /* H sqrt(x) */
};
/* (mantissa, fraction bits): the value is even / 2^n, n the low byte of odd as a
 * signed number. 11, 12, 25 and 26 (add, y - x, multiply, y / x) are slower than
 * the FPU, and 11 and 12 are wrong when the exponents differ by 32 or more. */

#define __COPEX_FN static __inline__ float __attribute__((__always_inline__, __nodebug__, __const__))

typedef union {
  unsigned long long __v;
  float __f[2];
  unsigned __u[2];
} __copex_pair;

static __inline__ __copex_pair __attribute__((__always_inline__, __nodebug__, __const__))
__copex_ff(float __x, float __y) {
  __copex_pair __p;
  __p.__f[0] = __x;
  __p.__f[1] = __y;
  return __p;
}
#define __COPEX(__mode, __x, __y) \
  (__extension__({ \
    __copex_pair __r; \
    __r.__v = __builtin_pi32v2_copex(__copex_ff((__x), (__y)).__v, (__mode)); \
    __r; \
  }))
/* one operand: the other word is not looked at */
#define __COPEX1(__mode, __x) __COPEX(__mode, __x, __x)

/* sin(pi x), cos(pi x): 2e-7 absolute. For an oscillator: a phase of -1 to 1 */
__COPEX_FN copex_sinpif(float __x) { return __COPEX1(COPEX_COS_SIN, __x).__f[1]; }
__COPEX_FN copex_cospif(float __x) { return __COPEX1(COPEX_COS_SIN, __x).__f[0]; }

/* sin(x), cos(x): 3e-7 absolute up to |x| = pi, 1e-6 up to 10; it grows with x */
__COPEX_FN copex_sinf(float __x) { return copex_sinpif(__x * 0.318309886f); }
__COPEX_FN copex_cosf(float __x) { return copex_cospif(__x * 0.318309886f); }

/* both for the price of one */
static __inline__ void __attribute__((__always_inline__, __nodebug__))
copex_sincosf(float __x, float *__sin, float *__cos) {
  __copex_pair __r = __COPEX1(COPEX_COS_SIN, __x * 0.318309886f);
  *__sin = __r.__f[1];
  *__cos = __r.__f[0];
}

/* tan(x): 3e-7 absolute up to 1, relative above it until near pi/2 */
__COPEX_FN copex_tanf(float __x) {
  __copex_pair __r = __COPEX1(COPEX_COS_SIN, __x * 0.318309886f);
  return __r.__f[1] / __r.__f[0];
}

/* exp(x): 2e-7 for |x| up to 31.99; past it the value at the end of the range
 * (1.3e-14, 7.8e13) */
__COPEX_FN copex_expf(float __x) {
  __x = __x < -31.99f ? -31.99f : __x;
  __x = __x > 31.99f ? 31.99f : __x;
  return __COPEX1(COPEX_EXP, __x).__f[0];
}

/* 2^x: 2e-6 for |x| up to 46 */
__COPEX_FN copex_exp2f(float __x) { return copex_expf(__x * 0.693147181f); }

/* ln(x): 3e-7 absolute around 1, 2e-7 elsewhere, for x from 2^-64 to 2^63 (5e-20
 * to 9e18). Past it, and for 0 and below, the value at the end of the range
 * (-44.4, 43.7): the instruction alone gives numbers of the wrong sign there. */
__COPEX_FN copex_logf(float __x) {
  __x = __x > 0x1p-64f ? __x : 0x1p-64f;
  __x = __x < 0x1.fffffep62f ? __x : 0x1.fffffep62f;
  return __COPEX1(COPEX_LOG, __x).__f[0];
}
__COPEX_FN copex_log2f(float __x) { return copex_logf(__x) * 1.442695041f; }
__COPEX_FN copex_log10f(float __x) { return copex_logf(__x) * 0.434294482f; }

/* x^y, x from 2^-64 to 2^63, the result within 1e-13 to 1e13:
 * 3e-7 (1 + |y ln(x)|) */
__COPEX_FN copex_powf(float __x, float __y) { return copex_expf(__y * copex_logf(__x)); }

/* tanh(x): 3e-7 absolute, for every x */
__COPEX_FN copex_tanhf(float __x) {
  __x = __x < -9.0f ? -9.0f : __x;
  __x = __x > 9.0f ? 9.0f : __x;
  return 1.0f - 2.0f / (__COPEX1(COPEX_EXP, __x + __x).__f[0] + 1.0f);
}

/* sqrt(x), x >= 0: 2e-7. (sqrtf of libm.a uses it too, and is exact.) */
__COPEX_FN copex_sqrtf(float __x) { return __COPEX1(COPEX_SQRT, __x).__f[0] * 1.207497067f; }

/* sqrt(x^2 + y^2), up to 2e38: 2e-7. The instruction is wrong when the exponents of x and y
 * differ by 32 or more; the larger is the result then. */
__COPEX_FN copex_hypotf(float __x, float __y) {
  __copex_pair __p = __copex_ff(__x, __y);
  int __d = (int)(__p.__u[0] >> 23 & 255) - (int)(__p.__u[1] >> 23 & 255);
  float __r = __COPEX(COPEX_HYPOT_ANGLE, __x, __y).__f[0] * 0.607252935f;
  if (__builtin_expect((unsigned)__d + 31u > 62u, 0))
    __r = __builtin_fabsf(__d > 0 ? __x : __y);
  return __r;
}

/* the angle of (x, y), -pi to pi: 3e-7 absolute, 0 for (0, 0) */
__COPEX_FN copex_atan2f(float __y, float __x) {
  __copex_pair __p = __copex_ff(__x, __y);
  int __d = (int)(__p.__u[0] >> 23 & 255) - (int)(__p.__u[1] >> 23 & 255);
  float __r = __COPEX(COPEX_HYPOT_ANGLE, __x, __y).__f[1];
  if (__builtin_expect((unsigned)__d + 31u > 62u, 0))
    __r = __builtin_copysignf(__d < 0 ? 0.5f : __x < 0 ? 1.0f : 0.0f, __y);
  return __r * 3.14159265f;
}

#undef __COPEX_FN

#endif /* __PI32V2_COPEX_H */
