; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s

; Adjacent identical-condition selects merge into one if block.

; CHECK-LABEL: merge_two_selects:
; CHECK:       if (r0 == 0) {
; CHECK-NEXT:  r5 = r4
; CHECK-NEXT:  r2 = r3
; CHECK-NEXT:  }
; CHECK-NOT:   if (r0
; CHECK:       rts
define void @merge_two_selects(i32 %c, ptr %p, i32 %a1, i32 %b1, i32 %a2, i32 %b2) {
  %cond = icmp ne i32 %c, 0
  %r1 = select i1 %cond, i32 %a1, i32 %b1
  %r2 = select i1 %cond, i32 %a2, i32 %b2
  store i32 %r1, ptr %p, align 4
  %p2 = getelementptr inbounds i32, ptr %p, i32 1
  store i32 %r2, ptr %p2, align 4
  ret void
}
