; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s

; Modified-immediate subtract and relational/equality compares.

; CHECK-LABEL: sub_modimm:
; CHECK:       r0 = r0 - 0x8000
; CHECK-NEXT:  rts
define i32 @sub_modimm(i32 %x) {
  %r = add i32 %x, -32768
  ret i32 %r
}

; CHECK-LABEL: cmp_modimm_select:
; CHECK:       if (r0 < 65536) {
; CHECK:       rts
define i32 @cmp_modimm_select(i32 %x, i32 %a, i32 %b) {
  %c = icmp uge i32 %x, 65536
  %r = select i1 %c, i32 %a, i32 %b
  ret i32 %r
}

declare void @sink()

; CHECK-LABEL: cmp_modimm_branch:
; CHECK:       if (r0 == 65536) {
; CHECK-NEXT:  goto sink
define void @cmp_modimm_branch(i32 %x) {
  %c = icmp eq i32 %x, 65536
  br i1 %c, label %then, label %done
then:
  tail call void @sink()
  br label %done
done:
  ret void
}
