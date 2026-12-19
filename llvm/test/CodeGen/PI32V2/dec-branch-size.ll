; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s
;
; dbnz reaches 64 KB and can't be relaxed: an inline asm's size counts.

; CHECK-LABEL: near:
; CHECK:       if (--r0 != 0) goto
define void @near(i32 %n) {
entry:
  br label %loop
loop:
  %i = phi i32 [ %n, %entry ], [ %d, %loop ]
  call void asm sideeffect ".space 50000 ; $0", "r"(i32 %i)
  %d = add i32 %i, -1
  %t = icmp eq i32 %d, 0
  br i1 %t, label %out, label %loop
out:
  ret void
}

; CHECK-LABEL: far:
; CHECK-NOT:   if (--
; CHECK:       .size far
define void @far(i32 %n) {
entry:
  br label %loop
loop:
  %i = phi i32 [ %n, %entry ], [ %d, %loop ]
  call void asm sideeffect ".space 61000 ; $0", "r"(i32 %i)
  %d = add i32 %i, -1
  %t = icmp eq i32 %d, 0
  br i1 %t, label %out, label %loop
out:
  ret void
}
