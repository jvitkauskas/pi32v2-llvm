; RUN: llc -mtriple=pi32v2 -mcpu=r3 -verify-machineinstrs < %s | FileCheck %s
;
; The load of the then part writes a register nothing uses; the else part
; reads it as it was before the block. One after the other, the write must not
; stay dead: the verifier found a use of an undefined register.

; CHECK-LABEL: prog:
; CHECK:       if (
; CHECK:       h[{{.*}}] (u)
; CHECK:       } else {
; CHECK:       b[{{.*}}] = r
define i32 @prog(ptr %p, i32 %x) minsize {
entry:
  %m = and i32 %x, 127
  %t = icmp eq i32 %m, 0
  br i1 %t, label %b, label %a
ret:
  ret i32 0
a:
  %v = load volatile i16, ptr null, align 2
  br label %ret
b:
  store i8 0, ptr null, align 1
  br label %ret
}
