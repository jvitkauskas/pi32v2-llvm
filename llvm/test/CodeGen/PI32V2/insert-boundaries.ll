; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=pi32v2 -mcpu=generic -O2 -verify-machineinstrs < %s | FileCheck %s

; The top field needs no explicit mask on the shifted input.
; CHECK-LABEL: top24:
; CHECK:       r0 <= insert(r1, p:8, l:24)
; CHECK-NEXT:  rts
define i32 @top24(i32 %a, i32 %b) {
  %lo = and i32 %a, 255
  %hi = shl i32 %b, 8
  %r = or i32 %hi, %lo
  ret i32 %r
}

; CHECK-LABEL: top31:
; CHECK:       r0 <= insert(r1, p:1, l:31)
; CHECK-NEXT:  rts
define i32 @top31(i32 %a, i32 %b) {
  %lo = and i32 %a, 1
  %hi = shl i32 %b, 1
  %r = or i32 %lo, %hi
  ret i32 %r
}

; CHECK-LABEL: one_bit:
; CHECK:       r0 <= insert(r1, p:8, l:1)
; CHECK-NEXT:  rts
define i32 @one_bit(i32 %a, i32 %b) {
  %keep = and i32 %a, -257
  %bit = and i32 %b, 1
  %field = shl i32 %bit, 8
  %r = or i32 %keep, %field
  ret i32 %r
}

; The base may contribute to bit 8, so it cannot be overwritten.
; CHECK-LABEL: overlap:
; CHECK-NOT:   insert(
; CHECK:       rts
define i32 @overlap(i32 %a, i32 %b) {
  %lo = and i32 %a, 511
  %hi = shl i32 %b, 8
  %r = or i32 %lo, %hi
  ret i32 %r
}

; CHECK-LABEL: set_bit:
; CHECK-NOT:   insert(
; CHECK:       rts
define i32 @set_bit(i32 %a) {
  %r = or i32 %a, 256
  ret i32 %r
}

; CHECK-LABEL: top_bit:
; CHECK:       r0 <= insert(r1, p:31, l:1)
; CHECK-NEXT:  rts
define i32 @top_bit(i32 %a, i32 %b) {
  %lo = and i32 %a, 2147483647
  %hi = shl i32 %b, 31
  %r = or i32 %lo, %hi
  ret i32 %r
}
