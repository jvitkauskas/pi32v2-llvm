; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs -pre-RA-sched=list-ilp < %s | FileCheck %s
;
; A pair reloaded from [r7+n] is two word loads. After frame index elimination
; the second must not define the whole pair: size reduction then took the first
; half's load for a value nobody reads and renamed it to a low register, whose
; load is shorter, and the pair's low half kept its old value.
; Keep the first two addends outside the immediate encodings so their
; registers maintain the pressure that forces the pair reload (as does the
; scheduler named above).

; CHECK-LABEL: f:
; CHECK:      r10 = [r7+[[#OFF:]]]
; CHECK-NEXT: r11 = [r7+[[#OFF+4]]]
; CHECK-NEXT: r3_r2 = r10 * r2 (u)


; Function Attrs: nounwind optsize
define dso_local i64 @f(ptr nofree noundef readonly captures(none) %p, i32 noundef %n, i32 noundef %k) local_unnamed_addr #0 {
entry:
  %add = add i32 %n, 1
  %vla = alloca i32, i32 %add, align 4
  call void @sink(ptr noundef nonnull %vla, i32 noundef %n) #2
  %arrayidx2 = getelementptr inbounds nuw i8, ptr %p, i32 8
  %0 = load i64, ptr %arrayidx2, align 4
  %add3 = add i64 %0, 12345
  %arrayidx4 = getelementptr inbounds nuw i8, ptr %p, i32 16
  %1 = load i64, ptr %arrayidx4, align 4
  %arrayidx6 = getelementptr inbounds nuw i8, ptr %p, i32 24
  %2 = load i64, ptr %arrayidx6, align 4
  %add7 = add i64 %2, 12347
  %call = call i64 @g(i64 noundef %add7, i32 noundef %k) #2
  %call10 = call i64 @g(i64 noundef %add3, i32 noundef %k) #2
  %add5 = shl i64 %1, 1
  %add11 = add i64 %add5, 124
  %conv12 = and i64 %call, 4294967295
  %conv14 = and i64 %call10, 4294967295
  %mul = mul nuw i64 %conv14, %conv12
  %call15 = call i64 @g(i64 noundef %mul, i32 noundef %k) #2
  %conv17 = and i64 %add11, 4294967294
  %conv19 = and i64 %mul, 4294967295
  %mul20 = mul nuw i64 %conv19, %conv17
  %shl = shl i64 %add11, 4
  call void @sink(ptr noundef nonnull %vla, i32 noundef %n) #2
  %mul22 = mul i64 %add3, 3
  %mul24 = mul i64 %add11, 5
  %mul26 = mul i64 %call, 7
  %mul28 = mul i64 %call15, 9
  %3 = load i32, ptr %vla, align 4
  %conv31 = zext i32 %3 to i64
  %xor = xor i64 %shl, %mul22
  %xor23 = xor i64 %xor, %mul24
  %xor25 = xor i64 %xor23, %mul26
  %xor27 = xor i64 %xor25, %mul28
  %xor29 = xor i64 %xor27, %mul20
  %xor32 = xor i64 %xor29, %conv31
  ret i64 %xor32
}

; Function Attrs: optsize
declare dso_local void @sink(ptr noundef, i32 noundef) local_unnamed_addr #1

; Function Attrs: optsize
declare dso_local i64 @g(i64 noundef, i32 noundef) local_unnamed_addr #1

attributes #0 = { nounwind optsize "frame-pointer"="all" "no-trapping-math"="true" "stack-protector-buffer-size"="8" "target-cpu"="r3" }
attributes #1 = { optsize "frame-pointer"="all" "no-trapping-math"="true" "stack-protector-buffer-size"="8" "target-cpu"="r3" }
attributes #2 = { nounwind optsize }
