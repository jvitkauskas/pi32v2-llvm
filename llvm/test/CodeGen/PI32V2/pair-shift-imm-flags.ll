; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -stop-after=finalize-isel < %s | FileCheck %s
;
; A pair shift by a constant writes psr, as the pair shift by a register does.
; Without the implicit def a later pass may place it between the two halves of
; a 64-bit subtract (sub; subc), where it changes the borrow.

; CHECK-LABEL: name: shl2
; CHECK:       LSL_PAIR_I {{.*}}, 2, implicit-def dead $psr
define i64 @shl2(i64 %x) {
  %r = shl i64 %x, 2
  ret i64 %r
}

; CHECK-LABEL: name: lshr5
; CHECK:       LSR_PAIR_I {{.*}}, 5, implicit-def dead $psr
define i64 @lshr5(i64 %x) {
  %r = lshr i64 %x, 5
  ret i64 %r
}

; CHECK-LABEL: name: ashr7
; CHECK:       ASR_PAIR_I {{.*}}, 7, implicit-def dead $psr
define i64 @ashr7(i64 %x) {
  %r = ashr i64 %x, 7
  ret i64 %r
}
