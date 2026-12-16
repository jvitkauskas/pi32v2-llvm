; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s --check-prefix=MIN
; RUN: sed 's/minsize optsize/optsize/' %s | llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs | FileCheck %s --check-prefix=HOIST
; RUN: sed 's/minsize optsize//' %s | llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs | FileCheck %s --check-prefix=HOIST

; Materializing the argument directly in r0 saves a move and a callee-saved
; register. Only make this trade at minsize.
declare void @consume(i32)

; MIN-LABEL: repeat:
; MIN-NOT:   123456789
; MIN:       .LBB{{[0-9]+}}_1:
; MIN:       r0 = 123456789
; MIN-NEXT:  call consume
; HOIST-LABEL: repeat:
; HOIST:       [[REG:r[0-9]+]] = 123456789
; HOIST:       .LBB{{[0-9]+}}_1:
; HOIST:       r0 = [[REG]]
; HOIST-NEXT:  call consume
define void @repeat(i32 %n) minsize optsize {
entry:
  br label %loop

loop:
  %i = phi i32 [ %n, %entry ], [ %dec, %loop ]
  call void @consume(i32 123456789)
  %dec = add i32 %i, -1
  %again = icmp ne i32 %dec, 0
  br i1 %again, label %loop, label %exit

exit:
  ret void
}
