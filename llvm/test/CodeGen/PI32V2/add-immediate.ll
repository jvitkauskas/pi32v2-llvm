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

; Both immediate forms produce the carry used by the high word.
; CHECK-LABEL: wide:
; CHECK:       r0 = r0 + 0x800000
; CHECK-NEXT:  r1 = r1 + {{r[0-9]+}} + c
define i64 @wide(i64 %a) {
  %r = add i64 %a, 8388608
  ret i64 %r
}

; CHECK-LABEL: small:
; CHECK:       r0 = r0 + 7
; CHECK-NEXT:  r1 = r1 + {{r[0-9]+}} + c
define i64 @small(i64 %a) {
  %r = add i64 %a, 7
  ret i64 %r
}

; CHECK-LABEL: negative:
; CHECK:       r0 += -7
; CHECK-NEXT:  r1 = r1 + {{r[0-9]+}} + c
define i64 @negative(i64 %a) {
  %r = add i64 %a, -7
  ret i64 %r
}

; A constant outside both encodings must stay in a register.
; CHECK-LABEL: large:
; CHECK:       [[BIAS:r[0-9]+]] = 123456789
; CHECK:       r0 = r0 + [[BIAS]]
; CHECK-NEXT:  r1 = r1 + {{r[0-9]+}} + c
define i64 @large(i64 %a) {
  %r = add i64 %a, 123456789
  ret i64 %r
}

; Only the negation is encodable. Use a subtract for a plain i32 add.
; CHECK-LABEL: subtract:
; CHECK:       r0 = r0 - 0x10000
; CHECK-NEXT:  rts
define i32 @subtract(i32 %x) {
  %r = add i32 %x, -65536
  ret i32 %r
}

; The high word still needs the add's carry.
; CHECK-LABEL: carry:
; CHECK-NOT:   - 0x10000
; CHECK:       + c
define i64 @carry(i64 %x) {
  %r = add i64 %x, 4294901760
  ret i64 %r
}
