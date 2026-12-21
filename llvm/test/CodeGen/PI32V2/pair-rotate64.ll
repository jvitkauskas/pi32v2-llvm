; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s

; 64-bit rotates lower to ror.pi / ror.pr.

; CHECK-LABEL: rl64_const:
; CHECK:       r1_r0 <>= 59
; CHECK-NEXT:  rts
define i64 @rl64_const(i64 %a) {
  %r = call i64 @llvm.fshl.i64(i64 %a, i64 %a, i64 5)
  ret i64 %r
}

; CHECK-LABEL: rr64_var:
; CHECK:       r1_r0 <>= r2
; CHECK-NEXT:  rts
define i64 @rr64_var(i64 %a, i32 %n) {
  %z1 = zext i32 %n to i64
  %shr = lshr i64 %a, %z1
  %sub = sub i32 64, %n
  %z2 = zext i32 %sub to i64
  %shl = shl i64 %a, %z2
  %r = or i64 %shl, %shr
  ret i64 %r
}

; CHECK-LABEL: rr64_masked:
; CHECK:       r1_r0 <>= r2
; CHECK-NEXT:  rts
define i64 @rr64_masked(i64 %a, i32 %n) {
  %m1 = and i32 %n, 63
  %z1 = zext i32 %m1 to i64
  %shr = lshr i64 %a, %z1
  %neg = sub i32 0, %n
  %m2 = and i32 %neg, 63
  %z2 = zext i32 %m2 to i64
  %shl = shl i64 %a, %z2
  %r = or i64 %shl, %shr
  ret i64 %r
}

; CHECK-LABEL: rl64_fshl_var:
; CHECK:       r2 = 0x0 - r2
; CHECK:       r1_r0 <>= r2
; CHECK-NEXT:  rts
define i64 @rl64_fshl_var(i64 %a, i64 %n) {
  %r = call i64 @llvm.fshl.i64(i64 %a, i64 %a, i64 %n)
  ret i64 %r
}

; By 32: only the halves swapped, no rotate.
; CHECK-LABEL: rot32_xor:
; CHECK-NOT:   <>=
; CHECK:       rts
define i64 @rot32_xor(i64 %x, i64 %y) {
  %r = call i64 @llvm.fshl.i64(i64 %x, i64 %x, i64 32)
  %z = xor i64 %r, %y
  ret i64 %z
}
