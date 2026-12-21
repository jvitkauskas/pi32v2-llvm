; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s

; Plain X | (B << P) into known-zero bits of X uses insert.rrii.

; CHECK-LABEL: pack4:
; CHECK:       r0 <= insert(r1, p:8, l:8)
; CHECK:       r0 <= insert(r2, p:16, l:8)
; CHECK:       r0 <= insert(r3, p:24, l:8)
; CHECK:       rts
define i32 @pack4(i8 zeroext %a, i8 zeroext %b, i8 zeroext %c, i8 zeroext %d) {
  %ea = zext i8 %a to i32
  %eb = zext i8 %b to i32
  %ec = zext i8 %c to i32
  %ed = zext i8 %d to i32
  %s1 = shl nuw nsw i32 %eb, 8
  %o1 = or disjoint i32 %ea, %s1
  %s2 = shl nuw nsw i32 %ec, 16
  %o2 = or disjoint i32 %o1, %s2
  %s3 = shl nuw i32 %ed, 24
  %o3 = or disjoint i32 %o2, %s3
  ret i32 %o3
}

; CHECK-LABEL: pack2_hi:
; CHECK:       r0 <= insert(r1, p:16, l:16)
; CHECK:       rts
define i32 @pack2_hi(i16 zeroext %lo, i32 %hi) {
  %elo = zext i16 %lo to i32
  %shi = shl i32 %hi, 16
  %res = or disjoint i32 %elo, %shi
  ret i32 %res
}

; Into a constant: shift and or (an insert would need the constant in a register).
; CHECK-LABEL: const_field:
; CHECK-NOT:   insert
; CHECK:       rts
define i32 @const_field(i32 %x) {
  %v = shl i32 %x, 8
  %r = or disjoint i32 %v, 176
  ret i32 %r
}
