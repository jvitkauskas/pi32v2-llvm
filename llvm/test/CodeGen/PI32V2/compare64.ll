; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s

; A 64-bit relational compare: subtract both words, read psr, test one bit:
; C (no borrow) unsigned, N ^ V signed.

; CHECK-LABEL: ult_sel:
; CHECK:       r{{[0-9]+}} = r0 - r2
; CHECK-NEXT:  r{{[0-9]+}} = r1 - r3 - !c
; CHECK-NEXT:  [[F:r[0-9]+]] = psr
; CHECK:       if (([[F]] & 0x2) {{[!=]}}= 0) {
define i32 @ult_sel(i64 %a, i64 %b) {
  %c = icmp ult i64 %a, %b
  %r = select i1 %c, i32 7, i32 12
  ret i32 %r
}

; Both words of the result in one block.
; CHECK-LABEL: smin:
; CHECK:       [[F:r[0-9]+]] = psr
; CHECK-NEXT:  [[G:r[0-9]+]] = [[F]] >> 3
; CHECK-NEXT:  [[F]] ^= [[G]]
; CHECK-NEXT:  if (([[F]] & 0x1) == 0) {
; CHECK-NEXT:  r0 = r2
; CHECK-NEXT:  r1 = r3
; CHECK-NEXT:  }
define i64 @smin(i64 %a, i64 %b) {
  %c = icmp slt i64 %a, %b
  %r = select i1 %c, i64 %a, i64 %b
  ret i64 %r
}

; a > 1000 is a >= 1001: the low word's constant is added negated.
; CHECK-LABEL: ugt_const:
; CHECK:       r{{[0-9]+}} = r0 + -1001
; CHECK-NEXT:  r{{[0-9]+}} = r1 - r{{[0-9]+}} - !c
define i32 @ugt_const(i64 %a) {
  %c = icmp ugt i64 %a, 1000
  %r = zext i1 %c to i32
  ret i32 %r
}

; Only the high word counts: no subtract.
; CHECK-LABEL: high_only:
; CHECK-NOT:   psr
; CHECK:       rts
define i32 @high_only(i64 %a) {
  %c = icmp ult i64 %a, 4294967296
  %r = zext i1 %c to i32
  ret i32 %r
}
