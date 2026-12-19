; RUN: llc -mtriple=pi32v2 -mcpu=r3 -verify-machineinstrs %s -o - | FileCheck %s

; An interrupt handler pushes {psr, reti} (8 bytes) before the saved GPRs.
; Incoming stack arguments sit above that 8-byte push, so their frame offsets
; must include it.

@g = external global i32

; CHECK-LABEL: isr_stack_arg:
; CHECK: [--sp] = {psr, reti}
; CHECK: [--sp] = {r4, r1, r0}
; CHECK: r4 = [sp+20]
; CHECK: {r4, r1, r0} = [sp++]
; CHECK: {psr, reti} = [sp++]
; CHECK: rti
define void @isr_stack_arg(i32 %a, i32 %b, i32 %c, i32 %d, i32 %e) #0 {
  %s1 = add i32 %a, %b
  %s2 = add i32 %s1, %c
  %s3 = add i32 %s2, %d
  %s4 = add i32 %s3, %e
  store volatile i32 %s4, ptr @g, align 4
  ret void
}

attributes #0 = { "interrupt" }
