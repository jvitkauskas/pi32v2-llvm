; RUN: llc -mtriple=pi32v2 -mcpu=ac791n < %s | FileCheck %s
; RUN: llc -mtriple=pi32v2 -mcpu=ac791n -O0 < %s | FileCheck %s
; RUN: llc -mtriple=pi32v2 -mcpu=r3 < %s | FileCheck %s
; RUN: llc -mtriple=pi32v2 -mcpu=ac791n -mattr=-copex < %s | FileCheck %s --check-prefix=GENERIC
; RUN: llc -mtriple=pi32v2 -mcpu=generic -mattr=+fprev1 < %s | FileCheck %s --check-prefix=GENERIC
; RUN: llc -mtriple=pi32v2 -mcpu=generic -mattr=+copex < %s | FileCheck %s --check-prefix=GENERIC
; RUN: llc -mtriple=pi32v2 -mcpu=generic -mattr=+fprev1,+copex < %s | FileCheck %s
; RUN: llc -mtriple=pi32v2 < %s | FileCheck %s --check-prefix=GENERIC
; Float functions that may be approximate are the runtime's, by the CORDIC instruction (PI32V2FastMath.cpp).

; GENERIC-NOT: __copex

; CHECK-LABEL: approximate:
; CHECK-DAG: __copex_sinf
; CHECK-DAG: __copex_cosf
; CHECK-DAG: __copex_tanf
; CHECK-DAG: __copex_expf
; CHECK-DAG: __copex_exp2f
; CHECK-DAG: __copex_exp10f
; CHECK-DAG: __copex_logf
; CHECK-DAG: __copex_log2f
; CHECK-DAG: __copex_log10f
; CHECK-DAG: __copex_tanhf
; CHECK-DAG: __copex_sqrtf
; CHECK: .size
define void @approximate(float %x, ptr %p) {
  %a = call afn float @llvm.sin.f32(float %x)
  store volatile float %a, ptr %p
  %b = call afn float @llvm.cos.f32(float %x)
  store volatile float %b, ptr %p
  %c = call afn float @llvm.tan.f32(float %x)
  store volatile float %c, ptr %p
  %d = call afn float @llvm.exp.f32(float %x)
  store volatile float %d, ptr %p
  %e = call afn float @llvm.exp2.f32(float %x)
  store volatile float %e, ptr %p
  %f = call afn float @llvm.exp10.f32(float %x)
  store volatile float %f, ptr %p
  %g = call afn float @llvm.log.f32(float %x)
  store volatile float %g, ptr %p
  %h = call afn float @llvm.log2.f32(float %x)
  store volatile float %h, ptr %p
  %i = call afn float @llvm.log10.f32(float %x)
  store volatile float %i, ptr %p
  %j = call afn float @llvm.tanh.f32(float %x)
  store volatile float %j, ptr %p
  %k = call afn float @llvm.sqrt.f32(float %x)
  store volatile float %k, ptr %p
  ret void
}

; CHECK-LABEL: two:
; CHECK-DAG: __copex_powf
; CHECK-DAG: __copex_atan2f
; CHECK-DAG: __copex_hypotf
; CHECK: .size
define float @two(float %x, float %y) {
  %a = call fast float @llvm.pow.f32(float %x, float %y)
  %b = call fast float @llvm.atan2.f32(float %a, float %y)
  %c = call fast float @hypotf(float %b, float %y) memory(none)
  %d = fadd float %c, 1.0
  ret float %d
}

; Not without the flag, for a double, for a call that sets errno, or with -fno-builtin.
; CHECK-LABEL: exact:
; CHECK-NOT: __copex
define float @exact(float %x, double %y, ptr %p) {
  %a = call nnan ninf nsz arcp contract reassoc float @llvm.sin.f32(float %x)
  %b = call fast double @llvm.sin.f64(double %y)
  store double %b, ptr %p
  %c = call fast float @hypotf(float %a, float %x)
  %d = call fast float @hypotf(float %c, float %x) nobuiltin memory(none)
  %e = call fast float @sinf(float %d)
  ret float %e
}

declare float @hypotf(float, float)
declare float @sinf(float)
