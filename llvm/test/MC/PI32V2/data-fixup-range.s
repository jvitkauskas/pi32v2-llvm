; RUN: split-file %s %t
; RUN: llvm-mc -triple=pi32v2 -filetype=obj %t/ok.s -o /dev/null
; RUN: not llvm-mc -triple=pi32v2 -filetype=obj %t/bad8_hi.s -o /dev/null 2>&1 | FileCheck %s
; RUN: not llvm-mc -triple=pi32v2 -filetype=obj %t/bad8_lo.s -o /dev/null 2>&1 | FileCheck %s
; RUN: not llvm-mc -triple=pi32v2 -filetype=obj %t/bad16_hi.s -o /dev/null 2>&1 | FileCheck %s

; Resolved 1- and 2-byte data fixups must report overflow instead of silently
; truncating.

; CHECK: error: value out of range

;--- ok.s
.text
  .byte (b - a) / 2
  .byte a - c
  .short (d - a) / 2
a:
  .space 128
c:
  .space 382
b:
  .space 130560
d:
  nop

;--- bad8_hi.s
.text
a:
  .byte (b - a) / 2
  .space 512
b:
  nop

;--- bad8_lo.s
.text
a:
  .byte a - b
  .space 129
b:
  nop

;--- bad16_hi.s
.text
a:
  .short (b - a) / 2
  .space 131072
b:
  nop
