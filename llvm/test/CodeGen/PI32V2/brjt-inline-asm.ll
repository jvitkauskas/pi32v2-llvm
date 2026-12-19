; RUN: llc -mtriple=pi32v2 -mcpu=r3 -filetype=obj -o - %s | llvm-objdump -d - | FileCheck %s

; Inline asm inside a switch body can expand unpredictably (.p2align, .space
; with fill, .rept), so cases placed after it must not use tbb/tbh byte or
; halfword tables whose offsets could overflow.

; CHECK-LABEL: <sw_asm>:
; CHECK-NOT: tbb
; CHECK-NOT: tbh
; CHECK: goto r
define i32 @sw_asm(i32 %x) {
entry:
  switch i32 %x, label %def [
    i32 0, label %c0
    i32 1, label %c1
    i32 2, label %c2
    i32 3, label %c3
    i32 4, label %c4
    i32 5, label %c5
    i32 6, label %c6
    i32 7, label %c7
    i32 8, label %c8
    i32 9, label %c9
    i32 10, label %c10
    i32 11, label %c11
  ]
c0:
  tail call void asm sideeffect ".p2align 6\0Anop", ""()
  ret i32 0
c1:
  tail call void asm sideeffect ".p2align 6\0Anop", ""()
  ret i32 1
c2:
  tail call void asm sideeffect ".p2align 6\0Anop", ""()
  ret i32 2
c3:
  tail call void asm sideeffect ".p2align 6\0Anop", ""()
  ret i32 3
c4:
  tail call void asm sideeffect ".p2align 6\0Anop", ""()
  ret i32 4
c5:
  tail call void asm sideeffect ".p2align 6\0Anop", ""()
  ret i32 5
c6:
  tail call void asm sideeffect ".p2align 6\0Anop", ""()
  ret i32 6
c7:
  tail call void asm sideeffect ".p2align 6\0Anop", ""()
  ret i32 7
c8:
  tail call void asm sideeffect ".p2align 6\0Anop", ""()
  ret i32 8
c9:
  tail call void asm sideeffect ".p2align 6\0Anop", ""()
  ret i32 9
c10:
  tail call void asm sideeffect ".p2align 6\0Anop", ""()
  ret i32 10
c11:
  tail call void asm sideeffect ".p2align 6\0Anop", ""()
  ret i32 11
def:
  ret i32 -1
}
