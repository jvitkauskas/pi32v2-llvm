; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs -regalloc=basic < %s | FileCheck %s
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs \
; RUN:     -stop-after=greedy < %s | FileCheck %s --check-prefix=SPILL
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs \
; RUN:     -stop-after=pi32v2-expand-pair-frame < %s | FileCheck %s --check-prefix=WORDS
;
; Ten 64-bit products live across two calls: more register pairs than the six
; callee-saved ones, so some are spilled and reloaded. The spiller takes one
; instruction per spill and per reload: with two word accesses by sub-register
; the machine verifier found "Instruction stores to dead spill slot" and "No
; live segment at def" after the greedy allocator, and the allocator reused a
; register that was still live. Each is one pseudo of the pair until register
; allocation is done, then the two words of its halves. Both word stores read
; the whole pair: a half may be defined only by the pair's implicit-def (an
; undef sub-register def), and without a reader of the pair machine copy
; propagation deleted that def and left the half's store reading an undefined
; register.

; SPILL:     STP_FI %{{[0-9]+}}, %stack.{{[0-9]+}}, 0 :: (store (s64) into %stack.
; SPILL:     %{{[0-9]+}}:gprpair{{[a-z]*}} = LDP_FI %stack.{{[0-9]+}}, 0 :: (load (s64) from %stack.
; SPILL-NOT: sub_lo:gprpair{{[a-z]*}} = LDW_FI
; SPILL-NOT: STW_FI %{{[0-9]+}}.sub_

; WORDS-NOT: LDP_FI
; WORDS-NOT: STP_FI
; WORDS:      STW_FI renamable $r{{[0-9]+}}, %stack.[[S:[0-9]+]], 0, implicit $r{{[0-9]+}}_r{{[0-9]+}} :: (store (s32) into %stack.[[S]])
; WORDS-NEXT: STW_FI renamable $r{{[0-9]+}}, %stack.[[S]], 4{{.*}} :: (store (s32) into %stack.[[S]] + 4)
; WORDS:      $r{{[0-9]+}} = LDW_FI %stack.[[L:[0-9]+]], 0 :: (load (s32) from %stack.[[L]])
; WORDS-NEXT: $r{{[0-9]+}} = LDW_FI %stack.[[L]], 4, implicit-def $r{{[0-9]+}}_r{{[0-9]+}} :: (load (s32) from %stack.[[L]] + 4)

; CHECK-LABEL: f:
; CHECK:       call sink
; CHECK:       call sink

declare void @sink(i64)

define i64 @f(ptr %a, ptr %b) {
entry:
  %a0 = load i32, ptr %a
  %b0 = load i32, ptr %b
  %x0 = zext i32 %a0 to i64
  %y0 = zext i32 %b0 to i64
  %p0 = mul nuw i64 %x0, %y0
  %pa1 = getelementptr inbounds i32, ptr %a, i32 1
  %pb1 = getelementptr inbounds i32, ptr %b, i32 1
  %a1 = load i32, ptr %pa1
  %b1 = load i32, ptr %pb1
  %x1 = zext i32 %a1 to i64
  %y1 = zext i32 %b1 to i64
  %p1 = mul nuw i64 %x1, %y1
  %pa2 = getelementptr inbounds i32, ptr %a, i32 2
  %pb2 = getelementptr inbounds i32, ptr %b, i32 2
  %a2 = load i32, ptr %pa2
  %b2 = load i32, ptr %pb2
  %x2 = zext i32 %a2 to i64
  %y2 = zext i32 %b2 to i64
  %p2 = mul nuw i64 %x2, %y2
  %pa3 = getelementptr inbounds i32, ptr %a, i32 3
  %pb3 = getelementptr inbounds i32, ptr %b, i32 3
  %a3 = load i32, ptr %pa3
  %b3 = load i32, ptr %pb3
  %x3 = zext i32 %a3 to i64
  %y3 = zext i32 %b3 to i64
  %p3 = mul nuw i64 %x3, %y3
  %pa4 = getelementptr inbounds i32, ptr %a, i32 4
  %pb4 = getelementptr inbounds i32, ptr %b, i32 4
  %a4 = load i32, ptr %pa4
  %b4 = load i32, ptr %pb4
  %x4 = zext i32 %a4 to i64
  %y4 = zext i32 %b4 to i64
  %p4 = mul nuw i64 %x4, %y4
  %pa5 = getelementptr inbounds i32, ptr %a, i32 5
  %pb5 = getelementptr inbounds i32, ptr %b, i32 5
  %a5 = load i32, ptr %pa5
  %b5 = load i32, ptr %pb5
  %x5 = zext i32 %a5 to i64
  %y5 = zext i32 %b5 to i64
  %p5 = mul nuw i64 %x5, %y5
  %pa6 = getelementptr inbounds i32, ptr %a, i32 6
  %pb6 = getelementptr inbounds i32, ptr %b, i32 6
  %a6 = load i32, ptr %pa6
  %b6 = load i32, ptr %pb6
  %x6 = zext i32 %a6 to i64
  %y6 = zext i32 %b6 to i64
  %p6 = mul nuw i64 %x6, %y6
  %pa7 = getelementptr inbounds i32, ptr %a, i32 7
  %pb7 = getelementptr inbounds i32, ptr %b, i32 7
  %a7 = load i32, ptr %pa7
  %b7 = load i32, ptr %pb7
  %x7 = zext i32 %a7 to i64
  %y7 = zext i32 %b7 to i64
  %p7 = mul nuw i64 %x7, %y7
  %pa8 = getelementptr inbounds i32, ptr %a, i32 8
  %pb8 = getelementptr inbounds i32, ptr %b, i32 8
  %a8 = load i32, ptr %pa8
  %b8 = load i32, ptr %pb8
  %x8 = zext i32 %a8 to i64
  %y8 = zext i32 %b8 to i64
  %p8 = mul nuw i64 %x8, %y8
  %pa9 = getelementptr inbounds i32, ptr %a, i32 9
  %pb9 = getelementptr inbounds i32, ptr %b, i32 9
  %a9 = load i32, ptr %pa9
  %b9 = load i32, ptr %pb9
  %x9 = zext i32 %a9 to i64
  %y9 = zext i32 %b9 to i64
  %p9 = mul nuw i64 %x9, %y9
  call void @sink(i64 %p0)
  call void @sink(i64 %p1)
  %s0 = lshr i64 %p0, 3
  %s1 = lshr i64 %p1, 5
  %s2 = lshr i64 %p2, 7
  %s3 = lshr i64 %p3, 9
  %s4 = lshr i64 %p4, 11
  %s5 = lshr i64 %p5, 13
  %s6 = lshr i64 %p6, 15
  %s7 = lshr i64 %p7, 17
  %s8 = lshr i64 %p8, 19
  %s9 = lshr i64 %p9, 21
  %t1 = add i64 %s0, %s1
  %t2 = add i64 %t1, %s2
  %t3 = add i64 %t2, %s3
  %t4 = add i64 %t3, %s4
  %t5 = add i64 %t4, %s5
  %t6 = add i64 %t5, %s6
  %t7 = add i64 %t6, %s7
  %t8 = add i64 %t7, %s8
  %t9 = add i64 %t8, %s9
  ret i64 %t9
}
