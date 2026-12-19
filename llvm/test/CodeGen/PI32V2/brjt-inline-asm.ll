; RUN: llc -mtriple=pi32v2 -mcpu=r3 -filetype=obj -o - %s | llvm-objdump -d - | FileCheck %s

; What a directive in an inline asm emits (.p2align, .rept, .space with a fill)
; isn't known, so the cases after one must not use a tbb or tbh table, whose
; entries could overflow.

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

; Instructions alone have a known size, a dot in an operand (r0.l) included: the
; byte table stays.
; CHECK-LABEL: <sw_asm_insts>:
; CHECK: tbb
define i32 @sw_asm_insts(i32 %x) {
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
  ]
c0:
  tail call void asm sideeffect "nop", "~{r0}"()
  ret i32 3
c1:
  tail call void asm sideeffect "csync", "~{r0}"()
  ret i32 10
c2:
  tail call void asm sideeffect "nop\0Acsync", "~{r0}"()
  ret i32 17
c3:
  tail call void asm sideeffect "r0.l = 1", "~{r0}"()
  ret i32 24
c4:
  tail call void asm sideeffect "nop", "~{r0}"()
  ret i32 31
c5:
  tail call void asm sideeffect "csync", "~{r0}"()
  ret i32 38
c6:
  tail call void asm sideeffect "nop", "~{r0}"()
  ret i32 45
c7:
  tail call void asm sideeffect "csync", "~{r0}"()
  ret i32 52
def:
  ret i32 -1
}

; One directive is enough, wherever it is in the asm.
; CHECK-LABEL: <sw_asm_rept>:
; CHECK-NOT: tbb
; CHECK-NOT: tbh
; CHECK: goto r
define i32 @sw_asm_rept(i32 %x) {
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
  ]
c0:
  tail call void asm sideeffect "nop\0A.rept 300\0Anop\0A.endr", "~{r0}"()
  ret i32 3
c1:
  tail call void asm sideeffect "csync", "~{r0}"()
  ret i32 10
c2:
  tail call void asm sideeffect "nop\0Acsync", "~{r0}"()
  ret i32 17
c3:
  tail call void asm sideeffect "r0.l = 1", "~{r0}"()
  ret i32 24
c4:
  tail call void asm sideeffect "nop", "~{r0}"()
  ret i32 31
c5:
  tail call void asm sideeffect "csync", "~{r0}"()
  ret i32 38
c6:
  tail call void asm sideeffect "nop", "~{r0}"()
  ret i32 45
c7:
  tail call void asm sideeffect "csync", "~{r0}"()
  ret i32 52
def:
  ret i32 -1
}
