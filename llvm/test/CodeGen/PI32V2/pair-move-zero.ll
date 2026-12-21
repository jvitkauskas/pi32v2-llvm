; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s

; Adjacent aligned pair moves and zeros fold to 2-byte mov.pair and li.zero_pair.

; CHECK-LABEL: ret_zero64:
; CHECK:       r1_r0 = 0
; CHECK-NEXT:  rts
define i64 @ret_zero64() {
  ret i64 0
}

declare i64 @callee(i64, i64)

; CHECK-LABEL: swap_pairs:
; CHECK:       r1_r0 = r3_r2
; CHECK:       call callee
define i64 @swap_pairs(i64 %a, i64 %b) {
  %r = call i64 @callee(i64 %b, i64 %a)
  ret i64 %r
}
