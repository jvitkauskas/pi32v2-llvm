; RUN: llc -mtriple=pi32v2 -mcpu=r3 -filetype=obj %s -o %t.o
; RUN: llvm-readobj -r %t.o | FileCheck %s --check-prefix=RELOCS
; RUN: llvm-dwarfdump --verify %t.o
; RUN: llvm-dwarfdump --debug-info --debug-line %t.o 2>&1 | FileCheck %s --implicit-check-not=warning: --implicit-check-not=error:
; RUN: llvm-objdump -d --source %t.o | FileCheck %s --check-prefix=SOURCE
; RUN: llvm-symbolizer --obj=%t.o --functions=linkage 0 | FileCheck %s --check-prefix=SYM

; The debug sections of an object file refer to each other, and to the code,
; with R_PI32V2_ABS32. The tools have to apply them to read the sections:
; llvm-dwarfdump warned about each, showed no names and crashed on the location
; list.

; RELOCS:     Section ({{.*}}) .rela.debug_info {
; RELOCS:       R_PI32V2_ABS32
; RELOCS:     Section ({{.*}}) .rela.debug_str_offsets {
; RELOCS:       R_PI32V2_ABS32
; RELOCS:     Section ({{.*}}) .rela.debug_line {
; RELOCS:       R_PI32V2_ABS32

; CHECK:      DW_AT_name ("relocs.c")
; CHECK:      DW_AT_comp_dir ("/dir")
; CHECK:      DW_AT_name ("first")
; CHECK:      DW_TAG_formal_parameter
; CHECK-NEXT:   DW_AT_location (indexed (0x0) loclist = 0x{{[0-9a-f]+}}:
; CHECK-NEXT:     [0x00000000, 0x[[#%.8x,]]): DW_OP_reg0 R0
; CHECK:        DW_AT_name ("x")
; CHECK:        DW_AT_type ({{.*}} "int")
; CHECK:      DW_AT_low_pc (0x[[#%.8x,SECOND:]])
; CHECK:      DW_AT_name ("second")
; CHECK:      name: "relocs.c"
; CHECK:      0x[[#%.16x,SECOND]] 6

; SOURCE: <first>:
; SOURCE: ; void first(int x) {
; SOURCE: <second>:
; SOURCE: ; void second(void) {

; SYM:      first
; SYM-NEXT: relocs.c:2:

define void @first(i32 %x) !dbg !7 {
    #dbg_value(i32 %x, !12, !DIExpression(), !13)
  call void @ext(i32 0), !dbg !14
  ret void, !dbg !15
}

define void @second() !dbg !16 {
  call void @ext(i32 1), !dbg !19
  ret void, !dbg !20
}

declare void @ext(i32)

!llvm.dbg.cu = !{!0}
!llvm.module.flags = !{!2, !3}

!0 = distinct !DICompileUnit(language: DW_LANG_C11, file: !1, isOptimized: true, runtimeVersion: 0, emissionKind: FullDebug, nameTableKind: None)
!1 = !DIFile(filename: "relocs.c", directory: "/dir", source: "void ext(int);\0Avoid first(int x) {\0A  ext(0);\0A}\0A\0Avoid second(void) {\0A  ext(1);\0A}\0A")
!2 = !{i32 7, !"Dwarf Version", i32 5}
!3 = !{i32 2, !"Debug Info Version", i32 3}
!7 = distinct !DISubprogram(name: "first", scope: !1, file: !1, line: 2, type: !8, scopeLine: 2, flags: DIFlagPrototyped, spFlags: DISPFlagDefinition | DISPFlagOptimized, unit: !0, retainedNodes: !11)
!8 = !DISubroutineType(types: !9)
!9 = !{null, !10}
!10 = !DIBasicType(name: "int", size: 32, encoding: DW_ATE_signed)
!11 = !{!12}
!12 = !DILocalVariable(name: "x", arg: 1, scope: !7, file: !1, line: 2, type: !10)
!13 = !DILocation(line: 2, column: 16, scope: !7)
!14 = !DILocation(line: 3, column: 3, scope: !7)
!15 = !DILocation(line: 4, column: 1, scope: !7)
!16 = distinct !DISubprogram(name: "second", scope: !1, file: !1, line: 6, type: !17, scopeLine: 6, spFlags: DISPFlagDefinition | DISPFlagOptimized, unit: !0)
!17 = !DISubroutineType(types: !18)
!18 = !{null}
!19 = !DILocation(line: 7, column: 3, scope: !16)
!20 = !DILocation(line: 8, column: 1, scope: !16)
