; RUN: llc -mtriple=pi32v2 -mcpu=r3 -force-dwarf-frame-section < %s | FileCheck %s
; RUN: llc -mtriple=pi32v2 -mcpu=r3 < %s | FileCheck %s --check-prefix=NONE

; Where the caller's sp and registers are, at every instruction. Only for
; debug information or unwind tables, and without a change to the code.

; NONE-NOT: .cfi_

declare void @h() nounwind
declare i32 @g(i32) nounwind
declare void @use(ptr) nounwind

; What follows the first return still has the frame.
; CHECK-LABEL: early:
; CHECK:      [--sp] = {rets, r6-r4}
; CHECK-NEXT: .cfi_def_cfa_offset 16
; CHECK-NEXT: .cfi_offset rets, -4
; CHECK-NEXT: .cfi_offset r6, -8
; CHECK-NEXT: .cfi_offset r5, -12
; CHECK-NEXT: .cfi_offset r4, -16
; CHECK-NEXT: sp += -16
; CHECK-NEXT: .cfi_def_cfa_offset 32
; CHECK:      sp += 16
; CHECK-NEXT: .cfi_def_cfa_offset 16
; CHECK-NEXT: {pc, r6-r4} = [sp++]
; CHECK-NEXT: .LBB
; CHECK-NEXT: .cfi_def_cfa_offset 32
; CHECK:      sp += 16
; CHECK-NEXT: .cfi_def_cfa_offset 16
; CHECK-NEXT: {pc, r6-r4} = [sp++]
; CHECK-NOT:  .cfi_{{[dor]}}
; CHECK:      .cfi_endproc
define i32 @early(i32 %x) nounwind {
  %a = alloca [4 x i32]
  %y = call i32 @g(i32 %x)
  %c = icmp eq i32 %y, 0
  br i1 %c, label %out, label %on, !prof !0
out:
  ret i32 %x
on:
  call void @use(ptr %a)
  call void @use(ptr %a)
  %z = add i32 %x, %y
  ret i32 %z
}

; r7 is the frame base: sp moves by an amount not known here.
; CHECK-LABEL: dynamic:
; CHECK:      .cfi_offset r7, -8
; CHECK:      r7 = sp
; CHECK-NEXT: .cfi_def_cfa_register r7
; CHECK:      sp = r7
; CHECK-NEXT: .cfi_def_cfa_register sp
; CHECK-NEXT: {pc, r7{{.*}}} = [sp++]
define void @dynamic(i32 %n) nounwind {
  %a = alloca i32, i32 %n
  call void @use(ptr %a)
  ret void
}

; The pushed arguments are room only, and the pop does not return.
; CHECK-LABEL: variadic:
; CHECK:      [--sp] = {r3-r1}
; CHECK-NEXT: .cfi_def_cfa_offset 12
; CHECK-NEXT: [--sp] = rets
; CHECK-NEXT: .cfi_def_cfa_offset 16
; CHECK-NEXT: .cfi_offset rets, -16
; CHECK:      {rets} = [sp++]
; CHECK-NEXT: .cfi_def_cfa_offset 12
; CHECK-NEXT: .cfi_restore rets
; CHECK-NEXT: sp += 12
; CHECK-NEXT: .cfi_def_cfa_offset 0
; CHECK-NEXT: rts
define void @variadic(i32 %n, ...) nounwind {
  %l = alloca ptr
  call void @llvm.va_start(ptr %l)
  %p = load ptr, ptr %l
  call void @use(ptr %p)
  ret void
}

; The outermost frame.
; CHECK-LABEL: handler:
; CHECK:      .cfi_undefined rets
; CHECK:      [--sp] = {psr, reti}
; CHECK-NEXT: .cfi_def_cfa_offset 8
; CHECK-NEXT: [--sp] = {rets, r3-r0}
; CHECK-NEXT: .cfi_def_cfa_offset 28
; CHECK-NEXT: .cfi_offset r3, -16
; CHECK-NOT:  .cfi_offset rets
; CHECK:      rti
define void @handler() nounwind "interrupt" {
  call void @h()
  ret void
}

; Nothing to say.
; CHECK-LABEL: leaf:
; CHECK:      .cfi_startproc
; CHECK-NOT:  .cfi_{{[dor]}}
; CHECK:      .cfi_endproc
define i32 @leaf(i32 %x) nounwind {
  %y = mul i32 %x, 3
  ret i32 %y
}

!0 = !{!"branch_weights", i32 1, i32 100}
