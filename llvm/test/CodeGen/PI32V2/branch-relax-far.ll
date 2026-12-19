; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O0 -verify-machineinstrs < %s | FileCheck --check-prefix=O0 %s
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs -pi32v2-cond-branch-range=1000 < %s | FileCheck --check-prefix=SHORT %s
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -filetype=obj < %s -o /dev/null
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O0 -filetype=obj < %s -o /dev/null
;
; A conditional branch reaches 64 KB, a goto 4 MiB: further away, the inverse
; condition jumps over a goto. The assembler used to stop at such a branch
; ("branch target out of range").

declare void @use(i32)

; CHECK-LABEL: forward:
; CHECK:       if (r0 != 0) goto [[NEAR:.L[A-Z0-9_]+]]
; CHECK-NEXT:  goto [[FAR:.L[A-Z0-9_]+]]
; CHECK-NEXT:  [[NEAR]]:
; CHECK:       .zero 70000
; CHECK:       [[FAR]]:
; O0-LABEL: forward:
; O0:         if (r0 != 0) goto [[NEAR:.L[A-Z0-9_]+]]
; O0:         goto [[FAR:.L[A-Z0-9_]+]]
; O0:         [[NEAR]]:
; O0:         .zero 70000
; O0:         [[FAR]]:
define void @forward(i32 %c) {
  %t = icmp eq i32 %c, 0
  br i1 %t, label %out, label %body
body:
  call void asm sideeffect ".space 70000", ""()
  br label %out
out:
  call void @use(i32 1)
  ret void
}

; Just in reach, with every instruction at its longest: as it was.
; CHECK-LABEL: in_reach:
; CHECK:       if (r0 == 0) goto [[FAR:.L[A-Z0-9_]+]]
; CHECK-NOT:   goto
; CHECK:       .zero 64000
; CHECK:       [[FAR]]:
; SHORT-LABEL: in_reach:
; SHORT:       if (r0 != 0) goto [[NEAR:.L[A-Z0-9_]+]]
; SHORT-NEXT:  goto [[FAR:.L[A-Z0-9_]+]]
define void @in_reach(i32 %c) {
  %t = icmp eq i32 %c, 0
  br i1 %t, label %out, label %body
body:
  call void asm sideeffect ".space 64000", ""()
  br label %out
out:
  call void @use(i32 1)
  ret void
}

; A loop's way back. dbnz has no inverse: none in a function this long.
; CHECK-LABEL: backward:
; CHECK:       [[LOOP:.L[A-Z0-9_]+]]:
; CHECK:       .zero 70000
; CHECK-NOT:   if (--
; CHECK:       if (r4 == 0) goto [[OUT:.L[A-Z0-9_]+]]
; CHECK:       goto [[LOOP]]
; CHECK:       [[OUT]]:
define void @backward(i32 %n) {
entry:
  br label %loop
loop:
  %i = phi i32 [ %n, %entry ], [ %d, %loop ]
  call void asm sideeffect ".space 70000", ""()
  call void @use(i32 %i)
  %d = add i32 %i, -1
  %t = icmp eq i32 %d, 0
  br i1 %t, label %out, label %loop
out:
  ret void
}

; A float condition's inverse is unordered.
; CHECK-LABEL: float_cond:
; CHECK:       iff ({{.*}}) goto [[NEAR:.L[A-Z0-9_]+]]
; CHECK:       goto [[FAR:.L[A-Z0-9_]+]]
; CHECK:       [[NEAR]]:
; CHECK:       .zero 70000
; CHECK:       [[FAR]]:
define void @float_cond(float %a, float %b) {
  %t = fcmp olt float %a, %b
  br i1 %t, label %body, label %out
body:
  call void asm sideeffect ".space 70000", ""()
  br label %out
out:
  call void @use(i32 1)
  ret void
}

; Both ways far.
; CHECK-LABEL: both:
; CHECK:       if (r{{[0-9]+}} {{[!=]}}= 0) goto [[NEAR:.L[A-Z0-9_]+]]
; CHECK-NEXT:  goto [[A:.L[A-Z0-9_]+]]
; CHECK:       [[NEAR]]:
; CHECK:       goto [[B:.L[A-Z0-9_]+]]
define void @both(i32 %n, i32 %m) {
entry:
  br label %a
a:
  call void asm sideeffect ".space 70000", ""()
  br label %mid
mid:
  %c = call i32 asm sideeffect "$0 = 1", "=r"()
  %t = icmp eq i32 %c, 0
  br i1 %t, label %a, label %b, !prof !0
other:
  call void asm sideeffect ".space 70000", ""()
  br label %b
b:
  %d = call i32 asm sideeffect "$0 = 2", "=r"()
  %u = icmp eq i32 %d, 0
  br i1 %u, label %mid, label %other, !prof !0
}
!0 = !{!"branch_weights", i32 1, i32 1}
