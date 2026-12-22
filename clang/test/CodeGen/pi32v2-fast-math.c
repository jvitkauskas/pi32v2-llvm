// RUN: %clang -target pi32v2 -mcpu=ac791n -O2 -ffast-math -S -o - %s | FileCheck %s --check-prefix=FAST
// RUN: %clang -target pi32v2 -mcpu=ac791n -O2 -fapprox-func -fno-math-errno -S -o - %s | FileCheck %s --check-prefix=FAST
// RUN: %clang -target pi32v2 -mcpu=ac791n -O2 -S -o - %s | FileCheck %s --check-prefix=EXACT
// RUN: %clang -target pi32v2 -mcpu=ac791n -O2 -ffast-math -fno-builtin -S -o - %s | FileCheck %s --check-prefix=EXACT
// RUN: %clang -target pi32v2 -O2 -ffast-math -S -o - %s | FileCheck %s --check-prefix=EXACT
// REQUIRES: pi32v2-registered-target
// math.h's functions by the CORDIC instruction, where the flags allow approximate ones.
float sinf(float), powf(float, float), hypotf(float, float), sqrtf(float);

// FAST: {{(call|goto)}} __copex_sinf
// EXACT: {{(call|goto)}} sinf
float f(float x) { return sinf(x); }
// FAST: {{(call|goto)}} __copex_powf
// EXACT: {{(call|goto)}} powf
float g(float x, float y) { return powf(x, y); }
// FAST: {{(call|goto)}} __copex_hypotf
// EXACT: {{(call|goto)}} hypotf
float h(float x, float y) { return hypotf(x, y); }
// FAST: {{(call|goto)}} __copex_sqrtf
// EXACT: {{(call|goto)}} sqrtf
float i(float x) { return sqrtf(x); }
