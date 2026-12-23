// RUN: %clang_cc1 -triple pi32v2 -target-cpu ac791n -O1 -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple pi32v2 -target-cpu ac791n -ffreestanding -Wall -Werror -pedantic -fsyntax-only %s
// RUN: %clang_cc1 -triple pi32v2 -target-cpu ac791n -ffreestanding -Wall -Werror -x c++ -fsyntax-only %s
// RUN: %clang_cc1 -triple pi32v2 -target-cpu r3 -ffreestanding -fsyntax-only %s
// RUN: %clang_cc1 -triple pi32v2 -target-cpu generic -target-feature +copex -ffreestanding -fsyntax-only %s
// RUN: not %clang_cc1 -triple pi32v2 -target-cpu ac791n -target-feature -copex -ffreestanding -fsyntax-only %s 2>&1 | FileCheck %s --check-prefix=GENERIC
// RUN: not %clang_cc1 -triple pi32v2 -ffreestanding -fsyntax-only %s 2>&1 | FileCheck %s --check-prefix=GENERIC
// REQUIRES: pi32v2-registered-target
// The CORDIC instruction as a builtin, and pi32v2_copex.h.
#include <pi32v2_copex.h>

// GENERIC: pi32v2_copex.h needs -mcpu=ac791n

// CHECK-LABEL: @raw(
// CHECK: call i64 asm "$0 = copex($1) ($2)", "=r,r,i"(i64 %x, i32 7)
unsigned long long raw(unsigned long long x) { return __builtin_pi32v2_copex(x, COPEX_FIX_LOG); }

// The hardware does not look at bits 7:5.
// CHECK-LABEL: @wide(
// CHECK: (i64 %x, i32 31)
unsigned long long wide(unsigned long long x) { return __builtin_pi32v2_copex(x, 255); }

// One instruction for both.
// CHECK-LABEL: @both(
// CHECK: copex
// CHECK-NOT: copex
// CHECK: ret
float both(float x) { return copex_sinf(x) + copex_cosf(x); }

// CHECK-LABEL: @angle(
// CHECK: (i64 {{.*}}, i32 17)
// CHECK: llvm.copysign.f32
float angle(float y, float x) { return copex_atan2f(y, x); }
