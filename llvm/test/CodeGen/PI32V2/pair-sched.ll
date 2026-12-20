; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs \
; RUN:     -stop-after=machine-scheduler %s -o - | FileCheck %s
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs %s -o - \
; RUN:     | FileCheck %s --check-prefix=ASM

; A two-pole filter's loop. A multiplication that does not need the sample goes
; between its load and its use, which would wait a cycle for it, and an operation
; independent of the stored value right before the store. Each can then be issued
; in parallel with the access, whatever registers they get. (In source order the
; subtraction follows the load, and the two instructions before the store are the
; stored value's and the counter's.)

; CHECK-LABEL: bb.1.loop:
; CHECK:       [[X:%[0-9]+]]:gpr = LD_W_L
; CHECK-NEXT:  MUL_F_RRR
; CHECK-NEXT:  SUB_F_RRR [[X]]
; CHECK:       ADD_S14_RRI
; CHECK-NEXT:  SUB_F_RRR
; CHECK-NEXT:  STW_POST

; ASM-LABEL: filter:
; ASM:       = r{{[0-9]+}} * r{{[0-9]+}} (f) #
; ASM-NEXT:  = [r{{[0-7]}}+0]
; ASM:       (f) #
; ASM-NEXT:  [r{{[0-7]}}++=4] = r
; ASM-NEXT:  if (--r
define void @filter(ptr %f, ptr %x0, i32 %n0) {
entry:
  %a = load float, ptr %f
  %bp = getelementptr i8, ptr %f, i32 4
  %b = load float, ptr %bp
  %cp = getelementptr i8, ptr %f, i32 8
  %c = load float, ptr %cp
  %gp = getelementptr i8, ptr %f, i32 12
  %g = load float, ptr %gp
  br label %loop

loop:
  %z2 = phi float [ 0.0, %entry ], [ %z2n, %loop ]
  %z1 = phi float [ 0.0, %entry ], [ %z1n, %loop ]
  %n = phi i32 [ %n0, %entry ], [ %n1, %loop ]
  %x = phi ptr [ %x0, %entry ], [ %x1, %loop ]
  %s = load float, ptr %x
  %d = fsub float %s, %z2
  %m1 = fmul float %a, %z1
  %m2 = fmul float %b, %d
  %u = fadd float %m1, %m2
  %m3 = fmul float %b, %z1
  %t = fadd float %z2, %m3
  %m4 = fmul float %c, %d
  %v = fadd float %t, %m4
  %u2 = fadd float %u, %u
  %z1n = fsub float %u2, %z1
  %v2 = fadd float %v, %v
  %z2n = fsub float %v2, %z2
  %o = fmul float %g, %v
  store float %o, ptr %x
  %x1 = getelementptr i8, ptr %x, i32 4
  %n1 = add i32 %n, -1
  %e = icmp eq i32 %n1, 0
  br i1 %e, label %done, label %loop

done:
  %z1p = getelementptr i8, ptr %f, i32 16
  store float %z1n, ptr %z1p
  %z2p = getelementptr i8, ptr %f, i32 20
  store float %z2n, ptr %z2p
  ret void
}
