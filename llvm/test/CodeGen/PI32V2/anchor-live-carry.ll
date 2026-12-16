; SPDX-FileCopyrightText: 2026 Julius Vitkauskas
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s

; The low sum has one address use, but its carry feeds the high sum.
; A pre-increment load cannot supply this carry.
; CHECK-LABEL: local_carry:
; CHECK:       {{r[0-9]+}} = {{r[0-9]+}} + 404
; CHECK:       + c
define i32 @local_carry(i64 %x) {
  %lo0 = trunc i64 %x to i32
  %b0 = add i32 %lo0, 400
  %p0 = inttoptr i32 %b0 to ptr
  %v0 = load volatile i32, ptr %p0
  %s = add i64 %x, 404
  %lo = trunc i64 %s to i32
  %p = inttoptr i32 %lo to ptr
  %v = load volatile i32, ptr %p
  %hi64 = lshr i64 %s, 32
  %hi = trunc i64 %hi64 to i32
  %r = add i32 %v, %hi
  %r2 = add i32 %r, %v0
  ret i32 %r2
}

; Sharing the first address across blocks would compute carry from
; x + 100000 instead of x + 100004. They differ for x.lo = -100004.
; CHECK-LABEL: shared_carry:
; CHECK:       [[BIAS:r[0-9]+]] = 100004
; CHECK:       {{r[0-9]+}} = {{r[0-9]+}} + [[BIAS]]
; CHECK:       + c
define i32 @shared_carry(i64 %x, i1 %c) null_pointer_is_valid {
entry:
  br i1 %c, label %a, label %b
a:
  %lo0 = trunc i64 %x to i32
  %b0 = add i32 %lo0, 100000
  %p0 = inttoptr i32 %b0 to ptr
  %v0 = load volatile i32, ptr %p0
  br label %b
b:
  %v0p = phi i32 [ %v0, %a ], [ 0, %entry ]
  %s = add i64 %x, 100004
  %lo = trunc i64 %s to i32
  %p = inttoptr i32 %lo to ptr
  %v = load volatile i32, ptr %p
  %hi64 = lshr i64 %s, 32
  %hi = trunc i64 %hi64 to i32
  %r = add i32 %v, %hi
  %r2 = add i32 %r, %v0p
  ret i32 %r2
}
