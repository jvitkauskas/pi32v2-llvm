; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s

; CHECK-LABEL: shared:
; CHECK:       if ({{r[0-9]+}} == 0) goto
define void @shared(i32 %x, i32 %y, ptr %p) {
  %z = and i32 %x, %y
  store volatile i32 %z, ptr %p
  %c = icmp eq i32 %z, 0
  br i1 %c, label %end, label %store
store:
  store volatile i32 0, ptr %p
  br label %end
end:
  ret void
}

; CHECK-LABEL: single:
; CHECK:       if (({{r[0-9]+}} & {{r[0-9]+}}) != 0) {
define void @single(i32 %x, i32 %y, ptr %p) {
  %z = and i32 %x, %y
  %c = icmp eq i32 %z, 0
  br i1 %c, label %end, label %store
store:
  store volatile i32 0, ptr %p
  br label %end
end:
  ret void
}
