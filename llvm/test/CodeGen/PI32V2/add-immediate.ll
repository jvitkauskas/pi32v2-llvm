; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s

; The rounding bias fits a modified immediate but not a signed 14-bit field.
; CHECK-LABEL: bias:
; CHECK:       r0 = r0 + 0x800000
define i32 @bias(i32 %a) {
  %r = add i32 %a, 8388608
  ret i32 %r
}

; For overlapping immediates, keep the short form.
; CHECK-LABEL: short_add:
; CHECK:       r0 = r0 + 7
define i32 @short_add(i32 %a) {
  %r = add i32 %a, 7
  ret i32 %r
}
