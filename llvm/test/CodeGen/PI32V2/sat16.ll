; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=pi32v2 -mcpu=generic -O2 -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -stop-after=finalize-isel < %s | FileCheck %s --check-prefix=MIR

declare i32 @llvm.smin.i32(i32, i32)
declare i32 @llvm.smax.i32(i32, i32)
declare i32 @llvm.umin.i32(i32, i32)

; MIR-LABEL: name: signed_clip
; MIR: SAT16_S_RR {{.*}}implicit-def dead $psr
; CHECK-LABEL: signed_clip:
; CHECK:       r0 = sat16(r0) (s)
; CHECK-NEXT:  rts
define i32 @signed_clip(i32 %x) {
  %lo = call i32 @llvm.smax.i32(i32 %x, i32 -32768)
  %r = call i32 @llvm.smin.i32(i32 %lo, i32 32767)
  ret i32 %r
}

; CHECK-LABEL: upper_first:
; CHECK:       r0 = sat16(r0) (s)
; CHECK-NEXT:  rts
define i32 @upper_first(i32 %x) {
  %hi = call i32 @llvm.smin.i32(i32 %x, i32 32767)
  %r = call i32 @llvm.smax.i32(i32 %hi, i32 -32768)
  ret i32 %r
}

; MIR-LABEL: name: unsigned_clip
; MIR: SAT16_U_RR {{.*}}implicit-def dead $psr
; CHECK-LABEL: unsigned_clip:
; CHECK:       r0 = sat16(r0) (u)
; CHECK-NEXT:  rts
define i32 @unsigned_clip(i32 %x) {
  %r = call i32 @llvm.umin.i32(i32 %x, i32 65535)
  ret i32 %r
}

; Negative inputs must produce zero, whereas sat16(u) returns 65535.
; CHECK-LABEL: signed_to_unsigned:
; CHECK-NOT:   sat16(
; CHECK:       rts
define i32 @signed_to_unsigned(i32 %x) {
  %lo = call i32 @llvm.smax.i32(i32 %x, i32 0)
  %r = call i32 @llvm.smin.i32(i32 %lo, i32 65535)
  ret i32 %r
}

; CHECK-LABEL: symmetric:
; CHECK-NOT:   sat16(
; CHECK:       rts
define i32 @symmetric(i32 %x) {
  %lo = call i32 @llvm.smax.i32(i32 %x, i32 -32767)
  %r = call i32 @llvm.smin.i32(i32 %lo, i32 32767)
  ret i32 %r
}

; The lower bound is also needed independently.
; CHECK-LABEL: shared:
; CHECK:       = smax(
; CHECK:       = smin(
define i32 @shared(i32 %x, ptr %p) {
  %lo = call i32 @llvm.smax.i32(i32 %x, i32 -32768)
  store i32 %lo, ptr %p
  %r = call i32 @llvm.smin.i32(i32 %lo, i32 32767)
  ret i32 %r
}
