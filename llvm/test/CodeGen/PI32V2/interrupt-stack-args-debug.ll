; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs %s -o - | FileCheck %s

; The debug location of an interrupt handler's stack argument is the slot the
; code uses, above the push of {psr, reti}.

; CHECK-LABEL: isr:
; CHECK: [--sp] = {psr, reti}
; CHECK: [--sp] = {rets, r3-r0}
; CHECK: ;DEBUG_VALUE: isr:e <- [DW_OP_plus_uconst 28, DW_OP_deref] $sp
; CHECK: r0 = sp + 28
define void @isr(i32 %a, i32 %b, i32 %c, i32 %d, i32 %e) "interrupt" !dbg !4 {
  %e.addr = alloca i32, align 4
  store i32 %e, ptr %e.addr, align 4
    #dbg_value(ptr %e.addr, !8, !DIExpression(DW_OP_deref), !9)
  call void @ext(ptr %e.addr), !dbg !9
  ret void, !dbg !9
}

; The same for a variable that stays in its slot, in .debug_info: DW_OP_fbreg 28.
; CHECK-LABEL: isr2:
; CHECK: r0 = sp + 28
; CHECK: DW_AT_location
; CHECK: .byte 145
; CHECK-NEXT: .byte 28
define void @isr2(i32 %a, i32 %b, i32 %c, i32 %d, i32 %e) "interrupt" !dbg !10 {
  %e.addr = alloca i32, align 4
  store i32 %e, ptr %e.addr, align 4
    #dbg_declare(ptr %e.addr, !12, !DIExpression(), !13)
  call void @ext(ptr %e.addr), !dbg !13
  ret void, !dbg !13
}

declare void @ext(ptr)

!llvm.dbg.cu = !{!0}
!llvm.module.flags = !{!2, !3}

!0 = distinct !DICompileUnit(language: DW_LANG_C11, file: !1, isOptimized: true, runtimeVersion: 0, emissionKind: FullDebug)
!1 = !DIFile(filename: "t.c", directory: "/")
!2 = !{i32 7, !"Dwarf Version", i32 5}
!3 = !{i32 2, !"Debug Info Version", i32 3}
!4 = distinct !DISubprogram(name: "isr", scope: !1, file: !1, line: 1, type: !5, spFlags: DISPFlagDefinition | DISPFlagOptimized, unit: !0)
!5 = !DISubroutineType(types: !6)
!6 = !{null, !7, !7, !7, !7, !7}
!7 = !DIBasicType(name: "int", size: 32, encoding: DW_ATE_signed)
!8 = !DILocalVariable(name: "e", arg: 5, scope: !4, file: !1, line: 1, type: !7)
!9 = !DILocation(line: 1, column: 1, scope: !4)
!10 = distinct !DISubprogram(name: "isr2", scope: !1, file: !1, line: 2, type: !5, spFlags: DISPFlagDefinition | DISPFlagOptimized, unit: !0)
!12 = !DILocalVariable(name: "e", arg: 5, scope: !10, file: !1, line: 2, type: !7)
!13 = !DILocation(line: 2, column: 1, scope: !10)
