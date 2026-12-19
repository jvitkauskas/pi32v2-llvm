; RUN: llc -mtriple=pi32v2 -mcpu=r3 -verify-machineinstrs %s -o - | FileCheck %s

declare i32 @sink(ptr)

; A tail call must not pass a pointer that can reach a local alloca through a
; select, phi, or freeze: the tail jump pops the caller's frame before @sink
; reads the pointer.

; CHECK-LABEL: via_select:
; CHECK: call sink
; CHECK-NOT: goto sink
define i32 @via_select(i1 %c, i32 %x) {
  %a = alloca i32, align 4
  %b = alloca i32, align 4
  store i32 %x, ptr %a, align 4
  store i32 42, ptr %b, align 4
  %p = select i1 %c, ptr %a, ptr %b
  %r = tail call i32 @sink(ptr %p)
  ret i32 %r
}

; CHECK-LABEL: via_phi_freeze:
; CHECK: call sink
; CHECK-NOT: goto sink
define i32 @via_phi_freeze(i1 %c, ptr %ext, i32 %x) {
entry:
  %a = alloca i32, align 4
  store i32 %x, ptr %a, align 4
  br i1 %c, label %left, label %merge
left:
  %f = freeze ptr %a
  br label %merge
merge:
  %p = phi ptr [ %f, %left ], [ %ext, %entry ]
  %r = tail call i32 @sink(ptr %p)
  ret i32 %r
}

; Selecting between incoming pointer arguments is still safe to tail-call.
; CHECK-LABEL: via_args_ok:
; CHECK: goto sink
; CHECK-NOT: call sink
define i32 @via_args_ok(i1 %c, ptr %p, ptr %q) {
  %s = select i1 %c, ptr %p, ptr %q
  %r = tail call i32 @sink(ptr %s)
  ret i32 %r
}
