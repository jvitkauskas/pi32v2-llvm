; RUN: llc -mtriple=pi32v2 -mcpu=ac791n -O2 -verify-machineinstrs < %s | FileCheck %s
;
; A return that restores the callee-saved registers and rets folds into the pop
; ({pc, ...} = [sp++]), which takes over the return's uses of the result
; registers. A result register the function leaves undefined (here the second
; byte of { i8, i8 }) stays an undef use: as a plain use, the machine verifier
; reported "Using an undefined physical register" after prologue/epilogue
; insertion.

declare void @g()

; CHECK-LABEL: f:
; CHECK: [--sp] = {rets, r4}
; CHECK: call g
; CHECK: r0 = r4
; CHECK: {pc, r4} = [sp++]
define { i8, i8 } @f(i8 %x) {
  call void @g()
  %r = insertvalue { i8, i8 } poison, i8 %x, 0
  %s = insertvalue { i8, i8 } %r, i8 undef, 1
  ret { i8, i8 } %s
}
