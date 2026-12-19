; REQUIRES: pi32v2
; RUN: llvm-mc -triple=pi32v2 -filetype=obj %s -o %t.o
; RUN: not ld.lld --section-start=.src=0x1c00000 --section-start=.dst=0x2001000 %t.o -o %t 2>&1 | FileCheck %s --check-prefix=ERR
; RUN: ld.lld -mllvm -pi32v2-far-thunks --section-start=.src=0x1c00000 --section-start=.dst=0x2001000 %t.o -o %t
; RUN: llvm-objdump -d %t | FileCheck %s
; ERR: relocation R_PI32V2_LONG_JUMP_23M2 out of range
; CHECK:      <_start>:
; CHECK-NEXT: call 8 <__PI32V2Thunk_far>
; CHECK-NEXT: goto 4 <__PI32V2Thunk_far>
; CHECK-NEXT: call 0 <near>
; CHECK:      <__PI32V2Thunk_far>:
; CHECK-NEXT: [--sp] = {rets, r3}
; CHECK-NEXT: r3 = 33558528
; CHECK-NEXT: [sp+4] = r3
; CHECK-NEXT: {pc, r3} = [sp++]
; CHECK-NOT:  __PI32V2Thunk_

; Both transfers fit at the limits of signed 22-bit halfword reach from PC+4.
; RUN: ld.lld -mllvm -pi32v2-far-thunks --section-start=.src=0x2000000 --section-start=.dst=0x2400002 %t.o -o %t
; RUN: llvm-objdump -d %t | FileCheck %s --check-prefix=DIRECT --implicit-check-not=__PI32V2Thunk_
; RUN: ld.lld -mllvm -pi32v2-far-thunks --section-start=.src=0x2000000 --section-start=.dst=0x1c00008 %t.o -o %t
; RUN: llvm-objdump -d %t | FileCheck %s --check-prefix=DIRECT --implicit-check-not=__PI32V2Thunk_
; DIRECT:      <_start>:
; DIRECT-NEXT: call {{.*}} <far>
; DIRECT-NEXT: goto {{.*}} <far>

; One more halfword backwards puts just the second transfer out of range.
; RUN: ld.lld -mllvm -pi32v2-far-thunks --section-start=.src=0x2000000 --section-start=.dst=0x1c00006 %t.o -o %t
; RUN: llvm-objdump -d %t | FileCheck %s --check-prefix=BACK
; BACK:      <_start>:
; BACK-NEXT: call {{.*}} <far>
; BACK-NEXT: goto {{.*}} <__PI32V2Thunk_far>

; A transfer to a plain label cannot assume a call-compatible stack.
; RUN: llvm-mc -triple=pi32v2 -filetype=obj -defsym=LABEL=1 %s -o %t.label.o
; RUN: not ld.lld -mllvm -pi32v2-far-thunks --section-start=.src=0x1c00000 --section-start=.dst=0x2001000 %t.label.o -o %t 2>&1 | FileCheck %s --check-prefix=ERR

.section .src,"ax",@progbits
.globl _start
_start:
  call far
  goto far
  call near
.type near,@function
near:
  rts

.section .dst,"ax",@progbits
.globl far
.ifndef LABEL
.type far,@function
.endif
far:
  rts
