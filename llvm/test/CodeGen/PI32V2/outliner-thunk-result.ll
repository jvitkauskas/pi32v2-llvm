; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -enable-machine-outliner -verify-machineinstrs < %s | FileCheck %s
; The thunk only needs r1 on entry. Its final call returns a value in r0.
; CHECK-LABEL: f0:
; CHECK: call [[THUNK:OUTLINED_FUNCTION_[0-9]+]]
; CHECK-LABEL: f1:
; CHECK: call [[THUNK]]
; CHECK: [[THUNK]]:
; CHECK: goto read_value

declare i32 @read_value()

define i32 @f0(i32 %unused, i32 %x, ptr %p) minsize optsize noinline {
  %addr = getelementptr i32, ptr %p, i32 0
  store volatile i32 %x, ptr %addr
  %c = icmp eq i32 %x, 0
  %y = zext i1 %c to i32
  %r = call i32 @read_value()
  %z = mul i32 %r, 101
  %out = add i32 %z, %y
  ret i32 %out
}

define i32 @f1(i32 %unused, i32 %x, ptr %p) minsize optsize noinline {
  %addr = getelementptr i32, ptr %p, i32 1
  store volatile i32 %x, ptr %addr
  %c = icmp eq i32 %x, 0
  %y = zext i1 %c to i32
  %r = call i32 @read_value()
  %z = mul i32 %r, 102
  %out = add i32 %z, %y
  ret i32 %out
}
