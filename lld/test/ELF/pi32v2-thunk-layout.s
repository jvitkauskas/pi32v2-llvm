; REQUIRES: pi32v2
; RUN: split-file %s %t
; RUN: llvm-mc -triple=pi32v2 -filetype=obj %t/regions.s -o %t/regions.o
; RUN: ld.lld -mllvm -pi32v2-far-thunks -T %t/regions.ld %t/regions.o -o %t/regions
; RUN: llvm-objdump -d %t/regions | FileCheck %s --check-prefix=REGIONS

; Both callers could reach a single thunk, but flash can be busy while RAM
; code runs and RAM may be uninitialized during startup.
; REGIONS-LABEL: Disassembly of section .ram:
; REGIONS:       <_start>:
; REGIONS-NEXT:  call 4 <__PI32V2Thunk_far>
; REGIONS:       01c7c008 <__PI32V2Thunk_far>:
; REGIONS-LABEL: Disassembly of section .flash:
; REGIONS:       <flash_caller>:
; REGIONS-NEXT:  call 4 <__PI32V2Thunk_far>
; REGIONS:       02000008 <__PI32V2Thunk_far>:

; The proposed thunk section starts at an odd offset before alignment. Keep
; the entry point at the beginning, even if a leading thunk would be in range.
; RUN: llvm-mc -triple=pi32v2 -filetype=obj -defsym=PAD=0 %t/odd.s -o %t/small.o
; RUN: ld.lld -mllvm -pi32v2-far-thunks -T %t/regions.ld %t/small.o -o %t/small
; RUN: llvm-nm -n %t/small | FileCheck %s --check-prefix=SMALL
; SMALL: 01c7c000 T _start
; SMALL: 01c7c008 t __PI32V2Thunk_far

; Here only a trailing thunk is reachable.
; RUN: llvm-mc -triple=pi32v2 -filetype=obj -defsym=PAD=0x400004 %t/odd.s -o %t/large.o
; RUN: ld.lld -mllvm -pi32v2-far-thunks --section-start=.ram=0x1c00000 --section-start=.dest=0x2500000 %t/large.o -o %t/large
; RUN: llvm-nm -n %t/large | FileCheck %s --check-prefix=LARGE
; LARGE: 01c00000 T _start
; LARGE: 0200000c t __PI32V2Thunk_far

; A misaligned function address must still fail.
; RUN: llvm-mc -triple=pi32v2 -filetype=obj -defsym=PAD=0 -defsym=BAD=1 %t/odd.s -o %t/bad.o
; RUN: not ld.lld -mllvm -pi32v2-far-thunks -T %t/regions.ld %t/bad.o -o %t/bad 2>&1 | FileCheck %s --check-prefix=BAD
; BAD: improper alignment for relocation R_PI32V2_LONG_JUMP_23M2

;--- regions.ld
SECTIONS {
  .ram 0x1c7c000 : { *(.ram) }
  .flash 0x2000000 : { *(.flash) }
  .dest 0x4000000 : { *(.dest) }
}

;--- regions.s
.section .ram,"ax",@progbits
.globl _start
_start:
  call far
  rts

.section .flash,"ax",@progbits
.globl flash_caller
flash_caller:
  call far
  rts

.section .dest,"ax",@progbits
.globl far
.type far,@function
far:
  rts

;--- odd.s
.section .ram,"ax",@progbits
.globl _start
_start:
  .space PAD
  call far
  rts
  .byte 0

.section .dest,"ax",@progbits
.globl far
.type far,@function
.ifdef BAD
  .byte 0
.endif
far:
  rts
