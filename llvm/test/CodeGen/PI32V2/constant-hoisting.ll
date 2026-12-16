; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s

; Sharing a base across unrelated adds would still require loading the
; difference into a register, followed by another register add.
; CHECK-LABEL: unrelated:
; CHECK-DAG:   = 123456789
; CHECK-DAG:   = 987654321
; CHECK:       rts
define i32 @unrelated(i32 %a, i32 %b) optsize {
  %x = add i32 %a, 123456789
  %y = add i32 %b, 987654321
  %r = xor i32 %x, %y
  ret i32 %r
}

; An encodable delta still allows constant hoisting to share the base.
; CHECK-LABEL: nearby:
; CHECK:       = 123456789
; CHECK:       + 7
; CHECK:       rts
define i32 @nearby(i32 %a, i32 %b) optsize {
  %x = add i32 %a, 123456789
  %y = add i32 %b, 123456796
  %r = xor i32 %x, %y
  ret i32 %r
}

; 2^23 fits the modified immediate form.
; CHECK-LABEL: modified:
; CHECK:       = 123456789
; CHECK:       + 0x800000
; CHECK:       rts
define i32 @modified(i32 %a, i32 %b) optsize {
  %x = add i32 %a, 123456789
  %y = add i32 %b, 131845397
  %r = xor i32 %x, %y
  ret i32 %r
}
