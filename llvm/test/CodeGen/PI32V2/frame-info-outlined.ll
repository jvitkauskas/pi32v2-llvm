; RUN: llc -mtriple=pi32v2 -mcpu=r3 -force-dwarf-frame-section -enable-machine-outliner < %s | FileCheck %s

; The common end of three functions, moved into one: it starts with their frame.

; CHECK-LABEL: f0:
; CHECK:      .cfi_def_cfa_offset 24
; CHECK-NOT:  .cfi_
; CHECK:      goto OUTLINED_FUNCTION_0

; CHECK-LABEL: OUTLINED_FUNCTION_0:
; CHECK:      .cfi_def_cfa_offset 24
; CHECK-NEXT: .cfi_offset rets, -4
; CHECK-NEXT: .cfi_offset r4, -8
; CHECK-NOT:  .cfi_
; CHECK:      sp += 16
; CHECK-NEXT: .cfi_def_cfa_offset 8
; CHECK-NEXT: {pc, r4} = [sp++]
; CHECK-NOT:  .cfi_def
; CHECK:      .cfi_endproc

declare void @use(ptr) nounwind
@g = external global i32

define i32 @f0(i32 %x) nounwind minsize optsize {
  %a = alloca [4 x i32]
  %y = add i32 %x, 7
  store i32 %y, ptr %a
  call void @use(ptr %a)
  %v = load i32, ptr %a
  %m = mul i32 %v, 1234567
  %s = xor i32 %m, %x
  %t = lshr i32 %s, 5
  store i32 %t, ptr @g
  ret i32 %t
}

define i32 @f1(i32 %x) nounwind minsize optsize {
  %a = alloca [4 x i32]
  %y = add i32 %x, 1007
  store i32 %y, ptr %a
  call void @use(ptr %a)
  %v = load i32, ptr %a
  %m = mul i32 %v, 1234567
  %s = xor i32 %m, %x
  %t = lshr i32 %s, 5
  store i32 %t, ptr @g
  ret i32 %t
}

define i32 @f2(i32 %x) nounwind minsize optsize {
  %a = alloca [4 x i32]
  %y = add i32 %x, 2007
  store i32 %y, ptr %a
  call void @use(ptr %a)
  %v = load i32, ptr %a
  %m = mul i32 %v, 1234567
  %s = xor i32 %m, %x
  %t = lshr i32 %s, 5
  store i32 %t, ptr @g
  ret i32 %t
}
