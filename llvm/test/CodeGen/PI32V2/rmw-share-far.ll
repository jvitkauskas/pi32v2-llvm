; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 < %s | FileCheck %s

; [r+n] op= x reaches n = -128..124 and has no pre-increment: past that, the
; accesses to one structure share an address.

; CHECK-LABEL: updates:
; CHECK:      r0 = r0 + 240
; CHECK-NEXT: [r0+0] += r1
; CHECK-NEXT: [r0+4] |= r1
; CHECK-NEXT: [r0+124] ^= 0x7
; CHECK-NEXT: rts
define void @updates(ptr %p, i32 %v) nounwind {
  %a = getelementptr i8, ptr %p, i32 240
  %b = getelementptr i8, ptr %p, i32 244
  %c = getelementptr i8, ptr %p, i32 364
  %x = load i32, ptr %a
  %x1 = add i32 %x, %v
  store i32 %x1, ptr %a
  %y = load i32, ptr %b
  %y1 = or i32 %y, %v
  store i32 %y1, ptr %b
  %z = load i32, ptr %c
  %z1 = xor i32 %z, 7
  store i32 %z1, ptr %c
  ret void
}

; One past the range has its own.
; CHECK-LABEL: too_far:
; CHECK-DAG:  r{{[0-9]+}} = r0 + 240
; CHECK-DAG:  r{{[0-9]+}} = r0 + 372
; CHECK:      rts
define void @too_far(ptr %p, i32 %v) nounwind {
  %a = getelementptr i8, ptr %p, i32 240
  %b = getelementptr i8, ptr %p, i32 372
  %x = load i32, ptr %a
  %x1 = add i32 %x, %v
  store i32 %x1, ptr %a
  %y = load i32, ptr %b
  %y1 = add i32 %y, %v
  store i32 %y1, ptr %b
  ret void
}

; It also uses the base that a store before it has stepped.
; CHECK-LABEL: after_store:
; CHECK:      [++r0=240] = r1
; CHECK-NEXT: [r0+100] += r1
; CHECK-NEXT: rts
define void @after_store(ptr %p, i32 %v) nounwind {
  %a = getelementptr i8, ptr %p, i32 240
  %b = getelementptr i8, ptr %p, i32 340
  store i32 %v, ptr %a
  %y = load i32, ptr %b
  %y1 = add i32 %y, %v
  store i32 %y1, ptr %b
  ret void
}
