; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 < %s | FileCheck %s
; Verify that when a function requires a frame pointer (r7), the 64-bit pair
; super-register r7_r6 is also reserved and never allocated to 64-bit ops.

declare void @use_ptr(ptr)

define i64 @vla_with_mul64(i32 %n, i32 %a, i32 %b, i32 %c, i32 %d, i32 %e, i32 %f) {
; CHECK-LABEL: vla_with_mul64:
; CHECK: r7 = sp
; CHECK-NOT: r7_r6
; CHECK: sp = r7
entry:
  %buf = alloca i32, i32 %n, align 4
  call void @use_ptr(ptr %buf)
  %a64 = sext i32 %a to i64
  %b64 = sext i32 %b to i64
  %c64 = sext i32 %c to i64
  %d64 = sext i32 %d to i64
  %e64 = sext i32 %e to i64
  %f64 = sext i32 %f to i64
  %p0 = mul nsw i64 %a64, %b64
  %p1 = mul nsw i64 %c64, %d64
  %p2 = mul nsw i64 %e64, %f64
  %s0 = add i64 %p0, %p1
  %s1 = add i64 %s0, %p2
  %s2 = ashr i64 %s1, 16
  ret i64 %s2
}

; The same with enough 64-bit values live in a loop that the allocator takes
; the pair if it may: r7 is not written between its setup and its use.
declare void @use_bytes(ptr)

define i64 @vla_with_loop64(i32 %n, i64 %p, i64 %q) {
; CHECK-LABEL: vla_with_loop64:
; CHECK: r7 = sp
; CHECK-NOT: {{[[:space:]]r7(_r6)? [^ ]*=}}
; CHECK: sp = r7
entry:
  %vla = alloca i8, i32 %n, align 1
  call void @use_bytes(ptr %vla)
  %any = icmp sgt i32 %n, 0
  br i1 %any, label %loop, label %exit

loop:
  %i = phi i32 [ %i.next, %loop ], [ 0, %entry ]
  %a = phi i64 [ %a.next, %loop ], [ %p, %entry ]
  %b = phi i64 [ %b.next, %loop ], [ %q, %entry ]
  %shl = shl i64 %a, 7
  %add = add i64 %shl, %b
  %shr = ashr i64 %b, 3
  %b.next = xor i64 %add, %shr
  %addr = getelementptr inbounds i8, ptr %vla, i32 %i
  %byte = load i8, ptr %addr, align 1
  %zero = icmp eq i8 %byte, 0
  %neg = sub i64 0, %add
  %a.next = select i1 %zero, i64 %add, i64 %neg
  %i.next = add nuw nsw i32 %i, 1
  %done = icmp eq i32 %i.next, %n
  br i1 %done, label %exit, label %loop

exit:
  %r = phi i64 [ %p, %entry ], [ %a.next, %loop ]
  ret i64 %r
}
