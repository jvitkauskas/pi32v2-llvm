; RUN: llc -mtriple=pi32v2 -mcpu=r3 -enable-machine-outliner -machine-outliner-reruns=1 < %s | FileCheck %s

; The first round makes functions of the common ends, which finish with a goto
; to @g. It returns through rets, so the second round must not call anything
; from them for the start that they share.

; CHECK-LABEL: OUTLINED_FUNCTION_0:
; CHECK-NOT:   call
; CHECK:       goto g
; CHECK-LABEL: OUTLINED_FUNCTION_1:
; CHECK-NOT:   call
; CHECK:       goto g
; CHECK-NOT:   call

declare i32 @g(i32, i32, i32, i32) nounwind

define i32 @f1(i32 %x) nounwind minsize optsize {
  %m = mul i32 %x, 11
  %a = add i32 %m, 100001
  %b = xor i32 %a, 200002
  %n = mul i32 %b, 17
  %c = add i32 %n, 300003
  %d = xor i32 %c, 400004
  %r = tail call i32 @g(i32 %a, i32 %b, i32 %c, i32 %d)
  ret i32 %r
}

define i32 @f2(i32 %x) nounwind minsize optsize {
  %m = mul i32 %x, 11
  %a = add i32 %m, 100001
  %b = xor i32 %a, 200002
  %n = mul i32 %b, 17
  %c = add i32 %n, 300003
  %d = xor i32 %c, 400004
  %r = tail call i32 @g(i32 %a, i32 %b, i32 %c, i32 %d)
  ret i32 %r
}

define i32 @f3(i32 %x) nounwind minsize optsize {
  %m = mul i32 %x, 11
  %a = add i32 %m, 100001
  %b = xor i32 %a, 200002
  %n = mul i32 %b, 23
  %c = add i32 %n, 500005
  %d = xor i32 %c, 600006
  %r = tail call i32 @g(i32 %a, i32 %b, i32 %c, i32 %d)
  ret i32 %r
}

define i32 @f4(i32 %x) nounwind minsize optsize {
  %m = mul i32 %x, 11
  %a = add i32 %m, 100001
  %b = xor i32 %a, 200002
  %n = mul i32 %b, 23
  %c = add i32 %n, 500005
  %d = xor i32 %c, 600006
  %r = tail call i32 @g(i32 %a, i32 %b, i32 %c, i32 %d)
  ret i32 %r
}
