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
