; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 < %s | FileCheck %s
; Verify that fmul + fadd/fsub selects madd.f.rrr / msub.f.rrr.

define float @madd_f32(float %acc, float %a, float %b) {
; CHECK-LABEL: madd_f32:
; CHECK: r0 += r1 * r2 (f)
; CHECK-NEXT: rts
  %p = fmul float %a, %b
  %r = fadd float %acc, %p
  ret float %r
}

define float @msub_f32(float %acc, float %a, float %b) {
; CHECK-LABEL: msub_f32:
; CHECK: r0 -= r1 * r2 (f)
; CHECK-NEXT: rts
  %p = fmul float %a, %b
  %r = fsub float %acc, %p
  ret float %r
}
