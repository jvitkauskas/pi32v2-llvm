; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s

; For speed too, a loop over one array steps its pointer.

; CHECK-LABEL: one:
; CHECK:       r{{[0-9]+}} = b[r{{[0-9]+}}++=1] (u)
define i32 @one(ptr %p) {
entry:
  br label %loop
loop:
  %i = phi i32 [ 0, %entry ], [ %n, %loop ]
  %g = getelementptr inbounds i8, ptr %p, i32 %i
  %c = load i8, ptr %g
  %n = add nuw i32 %i, 1
  %z = icmp eq i8 %c, 0
  br i1 %z, label %out, label %loop
out:
  ret i32 %i
}
