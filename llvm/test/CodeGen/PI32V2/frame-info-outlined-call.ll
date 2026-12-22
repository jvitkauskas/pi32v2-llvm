; RUN: llc -mtriple=pi32v2 -mcpu=r3 -force-dwarf-frame-section -enable-machine-outliner < %s | FileCheck %s

; What a call reaches must not move sp, or no frame information is right both
; at the call and in the piece: the common start keeps its sp += -120.

declare i32 @g(ptr, i32) nounwind

; CHECK-LABEL: f1:
; CHECK:      [--sp] = rets
; CHECK-NEXT: .cfi_def_cfa_offset 4
; CHECK-NEXT: .cfi_offset rets, -4
; CHECK-NEXT: sp += -120
; CHECK-NEXT: .cfi_def_cfa_offset 124
; CHECK-NEXT: call OUTLINED_FUNCTION_0
; CHECK-LABEL: OUTLINED_FUNCTION_0:
; CHECK-NOT:  .cfi_{{[dor]}}
; CHECK-NOT:  sp +=
; CHECK:      goto g

define i32 @f1(i32 %x) nounwind minsize optsize {
  %a = alloca [30 x i32]
  %y = mul i32 %x, 1234567
  %p = getelementptr i8, ptr %a, i32 4
  store i32 %y, ptr %p
  %z = mul i32 %x, 78912
  %q = getelementptr i8, ptr %a, i32 8
  store i32 %z, ptr %q
  %r = call i32 @g(ptr %a, i32 %x)
  %s = add i32 %r, 1
  ret i32 %s
}

define i32 @f2(i32 %x) nounwind minsize optsize {
  %a = alloca [30 x i32]
  %y = mul i32 %x, 1234567
  %p = getelementptr i8, ptr %a, i32 4
  store i32 %y, ptr %p
  %z = mul i32 %x, 78912
  %q = getelementptr i8, ptr %a, i32 8
  store i32 %z, ptr %q
  %r = call i32 @g(ptr %a, i32 %x)
  %s = add i32 %r, 2
  ret i32 %s
}

define i32 @f3(i32 %x) nounwind minsize optsize {
  %a = alloca [30 x i32]
  %y = mul i32 %x, 1234567
  %p = getelementptr i8, ptr %a, i32 4
  store i32 %y, ptr %p
  %z = mul i32 %x, 78912
  %q = getelementptr i8, ptr %a, i32 8
  store i32 %z, ptr %q
  %r = call i32 @g(ptr %a, i32 %x)
  %s = add i32 %r, 3
  ret i32 %s
}

define i32 @f4(i32 %x) nounwind minsize optsize {
  %a = alloca [30 x i32]
  %y = mul i32 %x, 1234567
  %p = getelementptr i8, ptr %a, i32 4
  store i32 %y, ptr %p
  %z = mul i32 %x, 78912
  %q = getelementptr i8, ptr %a, i32 8
  store i32 %z, ptr %q
  %r = call i32 @g(ptr %a, i32 %x)
  %s = add i32 %r, 4
  ret i32 %s
}
