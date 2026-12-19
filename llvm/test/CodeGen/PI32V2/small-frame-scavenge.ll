; RUN: llc -mtriple=pi32v2 -mcpu=r3 -verify-machineinstrs %s -o - | FileCheck %s

; A small frame with a negative or unaligned frame-index offset cannot use the
; direct [sp+n] form and still needs emergency scavenging slots under register
; pressure.

; CHECK-LABEL: small_unaligned:
; CHECK: rts
define i32 @small_unaligned(i32 %a, i32 %b, i32 %c, i32 %d, i32 %e, i32 %g,
                            i32 %h, i32 %i, i32 %j, i32 %k, i32 %l, i32 %m) {
  %slot = alloca i32, align 4
  %neg = getelementptr i8, ptr %slot, i32 -4
  store volatile i32 %a, ptr %neg, align 4
  %v0 = add i32 %a, %b
  %v1 = add i32 %c, %d
  %v2 = add i32 %e, %g
  %v3 = add i32 %h, %i
  %v4 = add i32 %j, %k
  %v5 = add i32 %l, %m
  %unaligned = getelementptr i8, ptr %slot, i32 1
  store volatile i32 %v0, ptr %unaligned, align 1
  %r = load volatile i32, ptr %unaligned, align 1
  %s1 = add i32 %v0, %v1
  %s2 = add i32 %v2, %v3
  %s3 = add i32 %v4, %v5
  %s4 = add i32 %s1, %s2
  %s5 = add i32 %s3, %s4
  %s6 = add i32 %s5, %r
  ret i32 %s6
}
