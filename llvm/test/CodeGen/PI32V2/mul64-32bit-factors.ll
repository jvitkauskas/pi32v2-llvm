; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s
;
; A 64-bit multiply whose factors both fit in 32 bits is one 32x32->64
; multiply, as JieLi's compiler makes it, not the three of a 64x64 product.
; Instruction selection sees the factors' extension only in its own block and
; not through a pair shift: PI32V2Div64Prepare makes the extension again
; before the multiply, and a pair shift that feeds a multiply gives its low
; word extended. (From fixed-point DSP code: a Q product shifted and multiplied
; again, a coefficient made before a loop, a gain known to be non-negative.)

; (((x + 1LL) >> 1) * g) >> 32
; CHECK-LABEL: rounded:
; CHECK-NOT:   {{ \* | \*= }}
; CHECK:       = r{{[0-9]+}} * r{{[0-9]+}} (s)
; CHECK-NOT:   {{ \* | \*= }}
; CHECK:       rts
define i32 @rounded(i32 %x, i32 %g) {
entry:
  %conv = sext i32 %x to i64
  %add = add nsw i64 %conv, 1
  %shr = ashr i64 %add, 1
  %conv1 = sext i32 %g to i64
  %mul = mul nsw i64 %shr, %conv1
  %shr2 = lshr i64 %mul, 32
  %conv3 = trunc nuw i64 %shr2 to i32
  ret i32 %conv3
}

; two Q products, the first shifted by 16 then multiplied again
; CHECK-LABEL: cascade:
; CHECK-COUNT-2: = r{{[0-9]+}} * r{{[0-9]+}} (s)
; CHECK-NOT:   {{ \* | \*= }}
; CHECK:       rts
define i32 @cascade(i32 %x, i16 signext %c, i32 %g) {
entry:
  %conv = sext i32 %x to i64
  %conv1 = sext i16 %c to i64
  %mul = mul nsw i64 %conv1, %conv
  %conv3 = ashr i64 %mul, 16
  %conv4 = sext i32 %g to i64
  %mul5 = mul nsw i64 %conv3, %conv4
  %shr6 = lshr i64 %mul5, 31
  %conv7 = trunc i64 %shr6 to i32
  ret i32 %conv7
}

; a Q31 coefficient made before the loop: one multiply in the loop
; CHECK-LABEL: coef:
; CHECK:       = r{{[0-9]+}} * r{{[0-9]+}} (s)
; CHECK:       .LBB{{[0-9_]+}}:
; CHECK-NOT:   {{ \* | \*= }}
; CHECK:       = r{{[0-9]+}} * r{{[0-9]+}} (s)
; CHECK-NOT:   {{ \* | \*= }}
; CHECK:       rts
define void @coef(ptr nofree captures(none) %buf, i32 %n, i32 %a, i32 %b) {
entry:
  %cmp14 = icmp sgt i32 %n, 0
  br i1 %cmp14, label %for.body.lr.ph, label %for.cond.cleanup

for.body.lr.ph: ; preds = %entry
  %conv1 = sext i32 %b to i64
  %conv = sext i32 %a to i64
  %mul = mul nsw i64 %conv1, %conv
  %conv5 = ashr i64 %mul, 32
  br label %for.body

for.cond.cleanup: ; preds = %for.body, %entry
  ret void

for.body: ; preds = %for.body.lr.ph, %for.body
  %i.015 = phi i32 [ 0, %for.body.lr.ph ], [ %inc, %for.body ]
  %arrayidx = getelementptr inbounds nuw [4 x i8], ptr %buf, i32 %i.015
  %0 = load i32, ptr %arrayidx, align 4
  %conv4 = sext i32 %0 to i64
  %mul6 = mul nsw i64 %conv5, %conv4
  %shr7 = lshr i64 %mul6, 31
  %conv8 = trunc i64 %shr7 to i32
  store i32 %conv8, ptr %arrayidx, align 4
  %inc = add nuw nsw i32 %i.015, 1
  %exitcond.not = icmp eq i32 %inc, %n
  br i1 %exitcond.not, label %for.cond.cleanup, label %for.body
}

; a gain known non-negative (zext nneg) times a signed sample
; CHECK-LABEL: gain:
; CHECK-NOT:   {{ \* | \*= }}
; CHECK:       = r{{[0-9]+}} * r{{[0-9]+}} (s)
; CHECK-NOT:   {{ \* | \*= }}
; CHECK:       rts
define i32 @gain(i32 %x, i32 %g) {
entry:
  %cmp = icmp slt i32 %g, 0
  %conv = sext i32 %x to i64
  %conv1 = zext nneg i32 %g to i64
  %mul = mul nsw i64 %conv1, %conv
  %shr = lshr i64 %mul, 31
  %conv2 = trunc i64 %shr to i32
  %retval.0 = select i1 %cmp, i32 0, i32 %conv2
  ret i32 %retval.0
}

; both factors non-negative: one unsigned multiply
; CHECK-LABEL: both:
; CHECK-NOT:   {{ \* | \*= }}
; CHECK:       = r{{[0-9]+}} * r{{[0-9]+}} (u)
; CHECK-NOT:   {{ \* | \*= }}
; CHECK:       rts
define i32 @both(i32 %x, i32 %y) {
entry:
  %shr = lshr i32 %x, 1
  %conv = zext nneg i32 %shr to i64
  %and = and i32 %y, 65535
  %conv1 = zext nneg i32 %and to i64
  %mul = mul nuw nsw i64 %conv1, %conv
  %shr2 = lshr i64 %mul, 20
  %conv3 = trunc nuw nsw i64 %shr2 to i32
  ret i32 %conv3
}

; a 64-bit factor: the 64x64 product, three multiplies
; CHECK-LABEL: wide:
; CHECK-COUNT-3: {{ \* | \*= }}
; CHECK-NOT:   {{ \* | \*= }}
; CHECK:       rts
define i64 @wide(i64 %a, i64 %b) {
entry:
  %mul = mul nsw i64 %b, %a
  ret i64 %mul
}

; CHECK-LABEL: wide_half:
; CHECK-COUNT-3: {{ \* | \*= }}
; CHECK-NOT:   {{ \* | \*= }}
; CHECK:       rts
define i64 @wide_half(i64 %a, i32 %b) {
entry:
  %conv = sext i32 %b to i64
  %mul = mul nsw i64 %a, %conv
  ret i64 %mul
}
