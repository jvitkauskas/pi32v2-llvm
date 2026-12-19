; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s --check-prefix=PLAIN
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -align-all-blocks=15 -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -align-all-blocks=15 -filetype=obj -o /dev/null %s
;
; dbnz reaches 64 KB and can't be relaxed: the padding before aligned blocks
; counts (the assembler rejected the branch).

; PLAIN-LABEL: f:
; PLAIN:       if (--r{{[0-9]+}} != 0) goto

; CHECK-LABEL: f:
; CHECK-NOT:   if (--
; CHECK:       .size f
define void @f(i32 %n, ptr %p) minsize optsize {
entry:
  br label %loop
loop:
  %i = phi i32 [ %n, %entry ], [ %d, %latch ]
  %a = load volatile i32, ptr %p
  %c = icmp eq i32 %a, 0
  br i1 %c, label %mid, label %b1
b1:
  call void @g(i32 1)
  call void @g(i32 2)
  call void @g(i32 3)
  br label %mid
mid:
  store volatile i32 3, ptr %p
  %a2 = load volatile i32, ptr %p
  %c2 = icmp eq i32 %a2, 0
  br i1 %c2, label %latch, label %b2
b2:
  call void @g(i32 1)
  call void @g(i32 2)
  call void @g(i32 3)
  br label %latch
latch:
  store volatile i32 4, ptr %p
  %d = add i32 %i, -1
  %t = icmp eq i32 %d, 0
  br i1 %t, label %out, label %loop
out:
  ret void
}

declare void @g(i32)
