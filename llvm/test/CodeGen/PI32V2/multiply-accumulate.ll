; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=pi32v2 -mcpu=generic -O2 -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -stop-after=finalize-isel < %s | FileCheck %s --check-prefix=MIR

; The scheduler must see both forms as clobbering the carry flag.
; MIR-LABEL: name: signed_acc
; MIR: MADD_S_PRR {{.*}}implicit-def dead $psr
; MIR-LABEL: name: unsigned_acc
; MIR: MADD_U_PRR {{.*}}implicit-def dead $psr

; The accumulator is both input and output. Both halves of the product
; must feed the same carry chain, in either operand order.
; CHECK-LABEL: signed_acc:
; CHECK:       r1_r0 += {{r[23]}} * {{r[23]}} (s)
; CHECK-NEXT:  rts
define i64 @signed_acc(i64 %z, i32 %x, i32 %y) {
  %a = sext i32 %x to i64
  %b = sext i32 %y to i64
  %p = mul i64 %a, %b
  %sum = add i64 %z, %p
  ret i64 %sum
}

; CHECK-LABEL: unsigned_acc:
; CHECK:       r1_r0 += {{r[23]}} * {{r[23]}} (u)
; CHECK-NEXT:  rts
define i64 @unsigned_acc(i64 %z, i32 %x, i32 %y) {
  %a = zext i32 %x to i64
  %b = zext i32 %y to i64
  %p = mul i64 %a, %b
  %sum = add i64 %p, %z
  ret i64 %sum
}

; Full-range Q24 must wrap on truncation. A saturating rounded shift
; would give a different result for large inputs.
; CHECK-LABEL: q24:
; CHECK-DAG:   {{r[0-9]+}} = 0{{$}}
; CHECK-DAG:   {{r[0-9]+}} = 0x800000
; CHECK:       += {{r[0-9]+}} * {{r[0-9]+}} (s)
; CHECK:       >>{{>?}}= 24
; CHECK:       rts
define i32 @q24(i32 %x, i32 %y) {
  %a = sext i32 %x to i64
  %b = sext i32 %y to i64
  %p = mul i64 %a, %b
  %biased = add i64 %p, 8388608
  %scaled = ashr i64 %biased, 24
  %result = trunc i64 %scaled to i32
  ret i32 %result
}

; A different rounding position should use the same pattern.
; CHECK-LABEL: q15:
; CHECK-DAG:   {{r[0-9]+}} = 0{{$}}
; CHECK-DAG:   {{r[0-9]+}} = 16384
; CHECK:       += {{r[0-9]+}} * {{r[0-9]+}} (s)
; CHECK:       >>{{>?}}= 15
define i32 @q15(i32 %x, i32 %y) {
  %a = sext i32 %x to i64
  %b = sext i32 %y to i64
  %p = mul i64 %a, %b
  %biased = add i64 %p, 16384
  %scaled = lshr i64 %biased, 15
  %result = trunc i64 %scaled to i32
  ret i32 %result
}

; Keep an ordinary immediate add when there is no rounding bias.
; CHECK-LABEL: offset:
; CHECK:       {{r[0-9]+_r[0-9]+}} = {{r[0-9]+}} * {{r[0-9]+}} (s)
; CHECK:       + c
define i64 @offset(i32 %x, i32 %y) {
  %a = sext i32 %x to i64
  %b = sext i32 %y to i64
  %p = mul i64 %a, %b
  %sum = add i64 %p, 7
  ret i64 %sum
}

; A power of two in the low word alone does not make a rounding bias.
; CHECK-LABEL: high_word:
; CHECK:       {{r[0-9]+_r[0-9]+}} = {{r[0-9]+}} * {{r[0-9]+}} (s)
; CHECK:       + c
define i64 @high_word(i32 %x, i32 %y) {
  %a = sext i32 %x to i64
  %b = sext i32 %y to i64
  %p = mul i64 %a, %b
  %sum = add i64 %p, 4294983680
  ret i64 %sum
}

; The original product must remain available to the store.
; CHECK-LABEL: shared:
; CHECK-NOT:   += {{r[0-9]+}} *
; CHECK:       {{r[0-9]+_r[0-9]+}} = {{r[0-9]+}} * {{r[0-9]+}} (u)
; CHECK-NOT:   += {{r[0-9]+}} *
; CHECK:       + c
; CHECK-NOT:   += {{r[0-9]+}} *
define i64 @shared(i64 %z, i32 %x, i32 %y, ptr %out) {
  %a = zext i32 %x to i64
  %b = zext i32 %y to i64
  %p = mul i64 %a, %b
  store i64 %p, ptr %out
  %sum = add i64 %z, %p
  ret i64 %sum
}

; The outgoing carry contributes to the upper 64 bits.
; CHECK-LABEL: longer_chain:
; CHECK-NOT:   += {{r[0-9]+}} *
; CHECK:       {{r[0-9]+_r[0-9]+}} = {{r[0-9]+}} * {{r[0-9]+}} (u)
; CHECK-NOT:   += {{r[0-9]+}} *
; CHECK:       + c
; CHECK-NOT:   += {{r[0-9]+}} *
define i128 @longer_chain(i128 %z, i32 %x, i32 %y) {
  %a = zext i32 %x to i128
  %b = zext i32 %y to i128
  %p = mul i128 %a, %b
  %sum = add i128 %z, %p
  ret i128 %sum
}

; MIR-LABEL: name: signed_sub
; MIR: MSUB_S_PRR {{.*}}implicit-def dead $psr
; CHECK-LABEL: signed_sub:
; CHECK:       r1_r0 -= {{r[23]}} * {{r[23]}} (s)
; CHECK-NEXT:  rts
define i64 @signed_sub(i64 %z, i32 %x, i32 %y) {
  %a = sext i32 %x to i64
  %b = sext i32 %y to i64
  %p = mul i64 %a, %b
  %diff = sub i64 %z, %p
  ret i64 %diff
}

; MIR-LABEL: name: unsigned_sub
; MIR: MSUB_U_PRR {{.*}}implicit-def dead $psr
; CHECK-LABEL: unsigned_sub:
; CHECK:       r1_r0 -= {{r[23]}} * {{r[23]}} (u)
; CHECK-NEXT:  rts
define i64 @unsigned_sub(i64 %z, i32 %x, i32 %y) {
  %a = zext i32 %x to i64
  %b = zext i32 %y to i64
  %p = mul i64 %a, %b
  %diff = sub i64 %z, %p
  ret i64 %diff
}

; CHECK-LABEL: product_first:
; CHECK-NOT:   -= {{r[0-9]+}} *
; CHECK:       {{r[0-9]+_r[0-9]+}} = {{r[0-9]+}} * {{r[0-9]+}} (u)
define i64 @product_first(i64 %z, i32 %x, i32 %y) {
  %a = zext i32 %x to i64
  %b = zext i32 %y to i64
  %p = mul i64 %a, %b
  %diff = sub i64 %p, %z
  ret i64 %diff
}
