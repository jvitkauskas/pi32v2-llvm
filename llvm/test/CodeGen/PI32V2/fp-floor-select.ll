; SPDX-FileCopyrightText: 2026 Julius Vitkauskas
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -show-mc-encoding < %s | FileCheck %s --check-prefix=ENC
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -mattr=-fprev1 -O2 -verify-machineinstrs < %s | \
; RUN:   FileCheck %s --check-prefix=SOFT --implicit-check-not='ftoi(' --implicit-check-not='iff ('

declare float @llvm.trunc.f32(float)

; The sign of a floating zero cannot affect a final integer conversion.
; CHECK-LABEL: rounded_index:
; CHECK: r0 = ftoi(r0) (floor)
; CHECK-NEXT: rts
; SOFT-LABEL: rounded_index:
; SOFT: call __fixsfsi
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

; CHECK-LABEL: trunc_index:
; CHECK-NOT: ftof(
; CHECK: r0 = ftoi(r0) (floor)
; CHECK-NEXT: rts
define i32 @trunc_index(float %a) {
  %t = call float @llvm.trunc.f32(float %a)
  %borrow = fcmp olt float %a, %t
  %prev = fadd float %t, -1.0
  %value = select i1 %borrow, float %prev, float %t
  %index = fptosi float %value to i32
  ret i32 %index
}

; A live llvm.trunc result must retain the sign of a stored -0.
; CHECK-LABEL: trunc_both_results:
; CHECK: [[F:r[0-9]+]] = ftof(r0) (floor)
; CHECK-DAG: r0 = ftoi(r0) (floor)
; CHECK-DAG: [r1+0] = [[F]]
; CHECK: rts
define i32 @trunc_both_results(float %a, ptr %out) {
  %t = call float @llvm.trunc.f32(float %a)
  %borrow = fcmp olt float %a, %t
  %prev = fadd float %t, -1.0
  %value = select i1 %borrow, float %prev, float %t
  store float %value, ptr %out
  %index = fptosi float %value to i32
  ret i32 %index
}

; Values in [2^31, 2^32) require the unsigned conversion.
; CHECK-LABEL: unsigned_index:
; CHECK-NOT: ftoi(
; CHECK: [[U:r[0-9]+]] = ftof(r0) (floor)
; CHECK-NEXT: r0 = ftou([[U]]) (trunc)
; CHECK-NEXT: rts
define i32 @unsigned_index(float %a) {
  %t = call float @llvm.trunc.f32(float %a)
  %borrow = fcmp olt float %a, %t
  %prev = fadd float %t, -1.0
  %value = select i1 %borrow, float %prev, float %t
  %index = fptoui float %value to i32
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

; CHECK-LABEL: unordered_compare:
; CHECK-NOT: (floor)
; CHECK: rts
define i32 @unordered_compare(float %a) {
  %t = call float @llvm.trunc.f32(float %a)
  %borrow = fcmp ult float %a, %t
  %prev = fadd float %t, -1.0
  %value = select i1 %borrow, float %prev, float %t
  %index = fptosi float %value to i32
  ret i32 %index
}

; CHECK-LABEL: different_input:
; CHECK-NOT: (floor)
; CHECK: rts
define i32 @different_input(float %a, float %b) {
  %t = call float @llvm.trunc.f32(float %a)
  %borrow = fcmp olt float %b, %t
  %prev = fadd float %t, -1.0
  %value = select i1 %borrow, float %prev, float %t
  %index = fptosi float %value to i32
  ret i32 %index
}

; CHECK-LABEL: swapped_arms:
; CHECK-NOT: (floor)
; CHECK: rts
define i32 @swapped_arms(float %a) {
  %t = call float @llvm.trunc.f32(float %a)
  %borrow = fcmp olt float %a, %t
  %prev = fadd float %t, -1.0
  %value = select i1 %borrow, float %t, float %prev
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
; CHECK: iff (r1 < r2) {
; CHECK-NEXT: r0 = [[NEG]]
; CHECK: rts
define float @gate_neg_zero(float %signal, float %level, float %limit) {
  %quiet = fcmp olt float %level, %limit
  %r = select i1 %quiet, float -0.0, float %signal
  ret float %r
}

; Pin the signal to a high register to check the short zero instruction.
; ENC-LABEL: gate_high:
; ENC: iff (r0 < r1) {
; ENC-NEXT: r8 = 0 ; encoding: [0xc0,0x14]
define void @gate_high(float %level, float %limit) {
  %signal = call float asm sideeffect "", "={r8}"()
  %quiet = fcmp olt float %level, %limit
  %r = select i1 %quiet, float 0.0, float %signal
  call void asm sideeffect "", "{r8}"(float %r)
  ret void
}

; The outer branch must skip the select without nesting two IF blocks.
; CHECK-LABEL: gate_conditional:
; CHECK: if (r3 == 0) goto [[DONE:\.LBB[0-9_]+]]
; CHECK: iff (r1 < r2) {
; CHECK-NEXT: r0 = 0
; CHECK-NEXT: }
; CHECK: [r3+0] = r0
; CHECK: [[DONE]]:
define void @gate_conditional(float %signal, float %level, float %limit, ptr %out) {
  %enabled = icmp ne ptr %out, null
  br i1 %enabled, label %then, label %done
then:
  %quiet = fcmp olt float %level, %limit
  %r = select i1 %quiet, float 0.0, float %signal
  store float %r, ptr %out
  br label %done
done:
  ret void
}
