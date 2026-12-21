; RUN: opt -mtriple=pi32v2 -mcpu=r3 -passes='loop-unroll<O2>' -S < %s | FileCheck %s

; Full unrolling stops at five sixths of LLVM's size limit: 16 copies are over
; it (LLVM's limit would take them), 4 are not.

; CHECK-LABEL: @four(
; CHECK-NOT:   br i1
; CHECK-LABEL: @sixteen(
; CHECK:       br i1
define void @four(ptr %d, ptr %s) {
entry:
  br label %loop
loop:
  %i = phi i32 [ 0, %entry ], [ %n, %loop ]
  %g = getelementptr inbounds i32, ptr %s, i32 %i
  %h = getelementptr inbounds i32, ptr %d, i32 %i
  %v = load i32, ptr %g
  %a = mul i32 %v, 77
  %b = xor i32 %a, %i
  store i32 %b, ptr %h
  %n = add nuw nsw i32 %i, 1
  %c = icmp eq i32 %n, 4
  br i1 %c, label %out, label %loop
out:
  ret void
}

define void @sixteen(ptr %d, ptr %s) {
entry:
  br label %loop
loop:
  %i = phi i32 [ 0, %entry ], [ %n, %loop ]
  %g = getelementptr inbounds i32, ptr %s, i32 %i
  %h = getelementptr inbounds i32, ptr %d, i32 %i
  %v = load i32, ptr %g
  %a = mul i32 %v, 77
  %b = xor i32 %a, %v
  %e = add i32 %b, 5
  %w = mul i32 %e, %v
  %f = xor i32 %w, %i
  store i32 %f, ptr %h
  %n = add nuw nsw i32 %i, 1
  %c = icmp eq i32 %n, 16
  br i1 %c, label %out, label %loop
out:
  ret void
}
