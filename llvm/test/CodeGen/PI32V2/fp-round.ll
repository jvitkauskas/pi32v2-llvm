; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -mattr=-fprev1 -O2 -verify-machineinstrs < %s | FileCheck %s --check-prefix=SOFT
; SOFT-NOT: ftof(
; SOFT-NOT: ftoi(
; SOFT-NOT: ftou(

; CHECK-LABEL: floor_f:
; CHECK:       r0 = ftof(r0) (floor)
; CHECK-NEXT:  rts
define float @floor_f(float %x) {
  %r = call float @llvm.floor.f32(float %x)
  ret float %r
}

; CHECK-LABEL: ceil_f:
; CHECK:       r0 = ftof(r0) (ceil)
define float @ceil_f(float %x) {
  %r = call float @llvm.ceil.f32(float %x)
  ret float %r
}

; CHECK-LABEL: trunc_f:
; CHECK:       r0 = ftof(r0) (trunc)
define float @trunc_f(float %x) {
  %r = call float @llvm.trunc.f32(float %x)
  ret float %r
}

; CHECK-LABEL: even_f:
; CHECK:       r0 = ftof(r0) (even)
define float @even_f(float %x) {
  %r = call float @llvm.roundeven.f32(float %x)
  ret float %r
}

; CHECK-LABEL: even_i:
; CHECK:       r0 = ftoi(r0) (even)
; CHECK-NEXT:  rts
define i32 @even_i(float %x) {
  %r = call float @llvm.roundeven.f32(float %x)
  %i = fptosi float %r to i32
  ret i32 %i
}

; CHECK-LABEL: ceil_u:
; CHECK:       r0 = ftou(r0) (ceil)
; CHECK-NEXT:  rts
define i32 @ceil_u(float %x) {
  %r = call float @llvm.ceil.f32(float %x)
  %i = fptoui float %r to i32
  ret i32 %i
}

; The integer round trip converts -0 to +0.
; CHECK-LABEL: manual_float:
; CHECK:       r0 = ftoi(r0) (floor)
; CHECK-NEXT:  r0 = itof(r0)
; CHECK-NEXT:  rts
define float @manual_float(float %x) {
  %i = fptosi float %x to i32
  %f = sitofp i32 %i to float
  %c = fcmp olt float %x, %f
  %dec = fadd float %f, -1.0
  %r = select i1 %c, float %dec, float %f
  ret float %r
}

; With trunc the sign of zero is preserved.
; CHECK-LABEL: manual_trunc:
; CHECK:       r0 = ftof(r0) (floor)
; CHECK-NEXT:  rts
define float @manual_trunc(float %x) {
  %f = call float @llvm.trunc.f32(float %x)
  %c = fcmp nnan olt float %x, %f
  %dec = fadd float %f, -1.0
  %r = select i1 %c, float %dec, float %f
  ret float %r
}

; CHECK-LABEL: manual_int:
; CHECK:       r0 = ftoi(r0) (floor)
; CHECK-NEXT:  rts
define i32 @manual_int(float %x) {
  %i = fptosi float %x to i32
  %f = sitofp i32 %i to float
  %c = fcmp olt float %x, %f
  %d = sext i1 %c to i32
  %r = add i32 %i, %d
  ret i32 %r
}

; CHECK-LABEL: unrelated:
; CHECK-NOT:   (floor)
; CHECK:       rts
define i32 @unrelated(float %x, float %y) {
  %i = fptosi float %x to i32
  %f = call float @llvm.trunc.f32(float %y)
  %c = fcmp olt float %x, %f
  %d = sext i1 %c to i32
  %r = add i32 %i, %d
  ret i32 %r
}

; NaN must produce zero, so a plain hardware conversion is insufficient.
; CHECK-LABEL: saturate:
; CHECK:       iff ({{.*}} u!=
define i32 @saturate(float %x) {
  %r = call i32 @llvm.fptosi.sat.i32.f32(float %x)
  ret i32 %r
}

; CHECK-LABEL: trunc_i:
; CHECK-NOT:   ftof(
; CHECK:       r0 = ftoi(r0) (trunc)
; CHECK-NEXT:  rts
define i32 @trunc_i(float %x) {
  %r = call float @llvm.trunc.f32(float %x)
  %i = fptosi float %r to i32
  ret i32 %i
}

; CHECK-LABEL: trunc_u:
; CHECK-NOT:   ftof(
; CHECK:       r0 = ftou(r0) (trunc)
; CHECK-NEXT:  rts
define i32 @trunc_u(float %x) {
  %r = call float @llvm.trunc.f32(float %x)
  %i = fptoui float %r to i32
  ret i32 %i
}
