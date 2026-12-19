; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s

; Use the fifth argument on both sides of a clobber of all GPRs. The only
; stack allocation should be the save of r4-r15. Reload the original word.
; CHECK-LABEL: incoming:
; CHECK:       = [sp+48]
; CHECK-NOT:   Spill
; CHECK:       r0 = [sp+48]
define i32 @incoming(i32 %a, i32 %b, i32 %c, i32 %d, i32 %x) {
  call void asm sideeffect "", "r"(i32 %x)
  call void asm sideeffect "", "~{r0},~{r1},~{r2},~{r3},~{r4},~{r5},~{r6},~{r7},~{r8},~{r9},~{r10},~{r11},~{r12},~{r13},~{r14},~{r15}"()
  ret i32 %x
}

; A mutable local cannot be reloaded after the second store.
; CHECK-LABEL: mutable:
; CHECK:       Folded Spill
; CHECK:       Folded Reload
define i32 @mutable(i32 %a) {
  %p = alloca i32
  store volatile i32 %a, ptr %p
  %x = load volatile i32, ptr %p
  store volatile i32 1, ptr %p
  call void asm sideeffect "", "~{r0},~{r1},~{r2},~{r3},~{r4},~{r5},~{r6},~{r7},~{r8},~{r9},~{r10},~{r11},~{r12},~{r13},~{r14},~{r15}"()
  ret i32 %x
}

; A distant argument needs address arithmetic. Keep its near spill slot
; instead of materializing a new address after the clobber.
; CHECK-LABEL: far_incoming:
; CHECK:       Folded Spill
; CHECK:       Folded Reload
define i32 @far_incoming(i32 %a, i32 %b, i32 %c, i32 %d, i32 %x) {
  %buf = alloca [1050 x i32], align 4
  call void asm sideeffect "", "r,r"(ptr %buf, i32 %x)
  call void asm sideeffect "", "~{r0},~{r1},~{r2},~{r3},~{r4},~{r5},~{r6},~{r7},~{r8},~{r9},~{r10},~{r11},~{r12},~{r13},~{r14},~{r15}"()
  ret i32 %x
}
