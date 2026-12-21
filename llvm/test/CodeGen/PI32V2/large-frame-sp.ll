; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s

declare void @use(ptr)

; Far SP frame accesses use sp + index register rather than chaining add.s14.
; CHECK-LABEL: big_frame_access:
; CHECK:       r1 = sp
; CHECK-NEXT:  r2 = 20004
; CHECK-NEXT:  [r1+r2] = r0
; CHECK:       call use
; CHECK:       r1 = sp
; CHECK-NEXT:  r0 = 20004
; CHECK-NEXT:  r0 = [r1+r0]
define i32 @big_frame_access(i32 %x) {
  %buf = alloca [5000 x i32], align 4
  %p = getelementptr inbounds [5000 x i32], ptr %buf, i32 0, i32 4999
  store i32 %x, ptr %p, align 4
  call void @use(ptr %buf)
  %v = load i32, ptr %p, align 4
  ret i32 %v
}
