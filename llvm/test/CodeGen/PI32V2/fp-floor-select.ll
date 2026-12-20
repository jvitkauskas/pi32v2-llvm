; SPDX-FileCopyrightText: 2026 Julius Vitkauskas
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -mattr=-fprev1 -O2 -verify-machineinstrs < %s | FileCheck %s --check-prefix=SOFT
; SOFT-NOT: ftoi(
; SOFT-NOT: iff (

; The sign of a floating zero cannot affect a final integer conversion.
; CHECK-LABEL: rounded_index:
; CHECK: r0 = ftoi(r0) (floor)
; CHECK-NEXT: rts
define i32 @rounded_index(float %a) {
  %k = fptosi float %a to i32
  %t = sitofp i32 %k to float
  %borrow = fcmp olt float %a, %t
  %prev = fadd float %t, -1.0
  %value = select i1 %borrow, float %prev, float %t
  %index = fptosi float %value to i32
  ret i32 %index
}

; The floating result must still convert -0 to +0.
; CHECK-LABEL: both_results:
; CHECK: [[I:r[0-9]+]] = ftoi(r0) (floor)
; CHECK-NOT: ftoi(
; CHECK: itof([[I]])
; CHECK-NOT: ftoi(
; CHECK: rts
define i32 @both_results(float %a, ptr %out) {
  %k = fptosi float %a to i32
  %t = sitofp i32 %k to float
  %borrow = fcmp olt float %a, %t
  %prev = fadd float %t, -1.0
  %value = select i1 %borrow, float %prev, float %t
  store float %value, ptr %out
  %index = fptosi float %value to i32
  ret i32 %index
}

; CHECK-LABEL: different_step:
; CHECK-NOT: (floor)
; CHECK: rts
define i32 @different_step(float %a) {
  %k = fptosi float %a to i32
  %t = sitofp i32 %k to float
  %borrow = fcmp olt float %a, %t
  %prev = fadd float %t, -2.0
  %value = select i1 %borrow, float %prev, float %t
  %index = fptosi float %value to i32
  ret i32 %index
}

; CHECK-LABEL: gate:
; CHECK-NOT: = 0{{$}}
; CHECK: iff (r1 < r2) {
; CHECK-NEXT: r0 = 0
; CHECK: rts
define float @gate(float %signal, float %level, float %limit) {
  %quiet = fcmp olt float %level, %limit
  %r = select i1 %quiet, float 0.0, float %signal
  ret float %r
}

; CHECK-LABEL: gate_neg_zero:
; CHECK: [[NEG:r[0-9]+]] = 0x80000000
; CHECK: r0 = [[NEG]]
; CHECK: rts
define float @gate_neg_zero(float %signal, float %level, float %limit) {
  %quiet = fcmp olt float %level, %limit
  %r = select i1 %quiet, float -0.0, float %signal
  ret float %r
}
