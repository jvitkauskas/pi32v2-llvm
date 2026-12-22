; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s
;
; Two selects of one condition make an if block within their block of code. A
; conditional branch after it was taken for one in its part, and could not be
; relaxed when its target was out of reach.

declare void @use(i32, i32)

; CHECK-LABEL: after_if:
; CHECK:       ifs (r2 > r3) {
; CHECK:       }
; CHECK-NEXT:  ifs ({{r[0-9]+ >= r[0-9]+}}) goto [[NEAR:.L[A-Z0-9_]+]]
; CHECK-NEXT:  goto [[FAR:.L[A-Z0-9_]+]]
; CHECK-NEXT:  [[NEAR]]:
; CHECK:       .zero 70000
; CHECK:       [[FAR]]:
define void @after_if(i32 %a, i32 %b, i32 %c, i32 %d) {
  %t = icmp sgt i32 %c, %d
  %p = select i1 %t, i32 %c, i32 %a
  %q = select i1 %t, i32 %d, i32 %b
  %u = icmp slt i32 %p, %q
  br i1 %u, label %out, label %body
body:
  call void asm sideeffect ".space 70000", ""()
  br label %out
out:
  call void @use(i32 %p, i32 %q)
  ret void
}
