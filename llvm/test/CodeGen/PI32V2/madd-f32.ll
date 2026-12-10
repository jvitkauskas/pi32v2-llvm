; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 < %s | FileCheck %s
; RUN: llc -mtriple=pi32v2 -O2 < %s | FileCheck %s --check-prefix=SOFT
; fmul and fadd/fsub as madd.f.rrr / msub.f.rrr, which round the product too:
; one instruction less but the same 4 cycles, and a # slot less, so only when
; optimizing for size, and not when the product has another use.

; SOFT-NOT: (f)

define float @madd_size(float %acc, float %a, float %b) optsize {
; CHECK-LABEL: madd_size:
; CHECK: r0 += r1 * r2 (f)
; CHECK-NEXT: rts
  %p = fmul float %a, %b
  %r = fadd float %acc, %p
  ret float %r
}

define float @madd_commuted_minsize(float %acc, float %a, float %b) minsize optsize {
; CHECK-LABEL: madd_commuted_minsize:
; CHECK: r0 += r1 * r2 (f)
; CHECK-NEXT: rts
  %p = fmul float %a, %b
  %r = fadd float %p, %acc
  ret float %r
}

define float @msub_size(float %acc, float %a, float %b) optsize {
; CHECK-LABEL: msub_size:
; CHECK: r0 -= r1 * r2 (f)
; CHECK-NEXT: rts
  %p = fmul float %a, %b
  %r = fsub float %acc, %p
  ret float %r
}

; a * b - c is not msub.f, which is c - a * b.
define float @mul_then_sub_size(float %c, float %a, float %b) optsize {
; CHECK-LABEL: mul_then_sub_size:
; CHECK-NOT: -= {{.*}}(f)
; CHECK: = r1 * r2 (f)
; CHECK: - r0 (f)
; CHECK: rts
  %p = fmul float %a, %b
  %r = fsub float %p, %c
  ret float %r
}

define float @madd_speed(float %acc, float %a, float %b) {
; CHECK-LABEL: madd_speed:
; CHECK-NOT: += {{.*}}(f)
; CHECK: = r1 * r2 (f)
; CHECK: + {{.*}}(f)
; CHECK: rts
  %p = fmul float %a, %b
  %r = fadd float %acc, %p
  ret float %r
}

define float @product_used_twice_size(float %a, float %b, float %c, ptr %out) optsize {
; CHECK-LABEL: product_used_twice_size:
; CHECK-NOT: += {{.*}}(f)
; CHECK: r0 * r1 (f)
; CHECK-NOT: * {{.*}}(f)
; CHECK: rts
  %p = fmul float %a, %b
  store float %p, ptr %out
  %r = fadd float %p, %c
  ret float %r
}
