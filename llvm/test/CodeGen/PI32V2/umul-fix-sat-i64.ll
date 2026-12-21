; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s
;
; A scale above 32: the product overflowed when its highest word has a bit at
; or above the scale (here 42 - 32 = 10). The second highest word was tested
; instead, so that products that fit saturated.

; 3.0 * 2.0 = 6.0
; CHECK-LABEL: fits:
; CHECK:       r0 = 0
; CHECK-NEXT:  r1 = 6144
; CHECK-NEXT:  rts
define i64 @fits() {
  %r = call i64 @llvm.umul.fix.sat.i64(i64 13194139533312, i64 8796093022208, i32 42)
  ret i64 %r
}

; 2097152.0 * 2.0 = 4194304.0, one more than fits
; CHECK-LABEL: saturates:
; CHECK:       r0 = -1
; CHECK-NEXT:  r1 = -1
; CHECK-NEXT:  rts
define i64 @saturates() {
  %r = call i64 @llvm.umul.fix.sat.i64(i64 9223372036854775808, i64 8796093022208, i32 42)
  ret i64 %r
}

; [[HH]] is the product's highest word.
; CHECK-LABEL: f:
; CHECK:       r9_r8 = r1 * r3 (u)
; CHECK-NEXT:  r1 = r9 + r4
; CHECK:       [[HH:r[0-9]+]] = r1 + r0 + c
; CHECK:       [[OVER:r[0-9]+]] = [[HH]] >> 10
; CHECK-NEXT:  if ([[OVER]] == 0) goto
; CHECK-NEXT:  r0 = -1
define i64 @f(i64 %a, i64 %b) {
  %r = call i64 @llvm.umul.fix.sat.i64(i64 %a, i64 %b, i32 42)
  ret i64 %r
}
