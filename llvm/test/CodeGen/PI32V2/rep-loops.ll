; RUN: llc -mtriple=pi32v2 -mcpu=r3 -verify-machineinstrs < %s | FileCheck %s --check-prefix=BASE
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -pi32v2-rep-loops -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -pi32v2-rep-loops -filetype=obj < %s | llvm-objdump -d - | FileCheck %s --check-prefix=OBJ
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -pi32v2-rep-loops < %s | llvm-mc -triple=pi32v2 -filetype=obj | llvm-objdump -d - | FileCheck %s --check-prefix=OBJ

; BASE-LABEL: dot:
; BASE-NOT: rep
; BASE: if (--
; CHECK-LABEL: dot:
; CHECK: rep 10 {
; CHECK-NOT: goto
; CHECK: }
; OBJ-LABEL: <dot>:
; OBJ: rep 8 10 {
define i32 @dot(ptr %a, ptr %b) optsize {
entry:
  br label %loop
loop:
  %i = phi i32 [ 0, %entry ], [ %next, %loop ]
  %acc = phi i32 [ 0, %entry ], [ %sum, %loop ]
  %pa = getelementptr i32, ptr %a, i32 %i
  %pb = getelementptr i32, ptr %b, i32 %i
  %x = load i32, ptr %pa, align 4
  %y = load i32, ptr %pb, align 4
  %p = mul i32 %x, %y
  %sum = add i32 %acc, %p
  %next = add nuw i32 %i, 1
  %done = icmp eq i32 %next, 10
  br i1 %done, label %exit, label %loop
exit:
  ret i32 %sum
}
