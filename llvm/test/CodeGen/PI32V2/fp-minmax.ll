; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -stop-after=finalize-isel < %s | FileCheck %s --check-prefix=MIR
; RUN: llc -mtriple=pi32v2 -mcpu=generic -O2 -verify-machineinstrs < %s | FileCheck %s --check-prefix=SOFT
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -mattr=-fprev1 -O2 -verify-machineinstrs < %s | FileCheck %s --check-prefix=SOFT

; SOFT-NOT: fmin(
; SOFT-NOT: fmax(

; MIR-LABEL: name: clip
; MIR: FMAX_RRR {{.*}}implicit-def dead $psr
; MIR: FMIN_RRR {{.*}}implicit-def dead $psr
; CHECK-LABEL: clip:
; CHECK:       = fmax(
; CHECK:       = fmin(
define float @clip(float %x) {
  %gt = fcmp ogt float %x, -1.5
  %lo = select i1 %gt, float %x, float -1.5
  %lt = fcmp olt float %lo, 1.5
  %hi = select i1 %lt, float %lo, float 1.5
  ret float %hi
}

; CHECK-LABEL: positive:
; CHECK:       = fmax(
define float @positive(float %x) {
  %c = fcmp ogt float %x, 0.0
  %r = select i1 %c, float %x, float 0.0
  ret float %r
}

; CHECK-LABEL: negative:
; CHECK:       = fmin(
define float @negative(float %x) {
  %c = fcmp olt float %x, -0.0
  %r = select i1 %c, float %x, float -0.0
  ret float %r
}

; The sign of a zero tie would change in each of these.
; CHECK-LABEL: min_plus_zero:
; CHECK-NOT:   fmin(
; CHECK:       rts
define float @min_plus_zero(float %x) {
  %c = fcmp olt float %x, 0.0
  %r = select i1 %c, float %x, float 0.0
  ret float %r
}

; CHECK-LABEL: max_minus_zero:
; CHECK-NOT:   fmax(
; CHECK:       rts
define float @max_minus_zero(float %x) {
  %c = fcmp ogt float %x, -0.0
  %r = select i1 %c, float %x, float -0.0
  ret float %r
}

; A NaN x is returned unchanged.
; CHECK-LABEL: nan_input:
; CHECK-NOT:   fmin(
; CHECK:       rts
define float @nan_input(float %x) {
  %c = fcmp ogt float %x, 1.0
  %r = select i1 %c, float 1.0, float %x
  ret float %r
}

; A NaN y must win over a numeric x.
; CHECK-LABEL: two_variables:
; CHECK-NOT:   fmax(
; CHECK:       rts
define float @two_variables(float %x, float %y) {
  %c = fcmp ogt float %x, %y
  %r = select i1 %c, float %x, float %y
  ret float %r
}

; The unordered comparison selects x when x is NaN.
; CHECK-LABEL: unordered:
; CHECK-NOT:   fmax(
; CHECK:       rts
define float @unordered(float %x) {
  %c = fcmp ugt float %x, 1.0
  %r = select i1 %c, float %x, float 1.0
  ret float %r
}

; nnan may turn ordered comparisons into SETGT and SETLT.
; CHECK-LABEL: clip_nnan:
; CHECK:       = fmax(
; CHECK:       = fmin(
define float @clip_nnan(float %x) {
  %gt = fcmp nnan ogt float %x, -1.5
  %lo = select i1 %gt, float %x, float -1.5
  %lt = fcmp nnan olt float %lo, 1.5
  %hi = select i1 %lt, float %lo, float 1.5
  ret float %hi
}

; nnan alone does not permit changing a zero's sign.
; CHECK-LABEL: min_plus_zero_nnan:
; CHECK-NOT:   fmin(
; CHECK:       rts
define float @min_plus_zero_nnan(float %x) {
  %c = fcmp nnan olt float %x, 0.0
  %r = select i1 %c, float %x, float 0.0
  ret float %r
}

; Inclusive comparisons keep x on a tie, reversing the safe zero sign.
; CHECK-LABEL: inclusive:
; CHECK:       = fmax(
define float @inclusive(float %x) {
  %c = fcmp oge float %x, -0.0
  %r = select i1 %c, float %x, float -0.0
  ret float %r
}

; CHECK-LABEL: inclusive_wrong_zero:
; CHECK-NOT:   fmin(
; CHECK:       rts
define float @inclusive_wrong_zero(float %x) {
  %c = fcmp ole float %x, -0.0
  %r = select i1 %c, float %x, float -0.0
  ret float %r
}

; CHECK-LABEL: number_min:
; CHECK:       = fmin(
; CHECK-NEXT:  rts
define float @number_min(float %x, float %y) {
  %r = call float @llvm.minnum.f32(float %x, float %y)
  ret float %r
}

; CHECK-LABEL: number_max:
; CHECK:       = fmax(
; CHECK-NEXT:  rts
define float @number_max(float %x, float %y) {
  %r = call float @llvm.maximumnum.f32(float %x, float %y)
  ret float %r
}

; CHECK-LABEL: max_nnan:
; CHECK:       = fmax(
; CHECK-NEXT:  rts
define float @max_nnan(float %x, float %y) {
  %r = call nnan float @llvm.maximum.f32(float %x, float %y)
  ret float %r
}

; Without nnan, minimum must propagate a single NaN.
; CHECK-LABEL: propagate:
; CHECK:       iff ({{.*}} u!=
; CHECK:       rts
define float @propagate(float %x, float %y) {
  %r = call float @llvm.minimum.f32(float %x, float %y)
  ret float %r
}
