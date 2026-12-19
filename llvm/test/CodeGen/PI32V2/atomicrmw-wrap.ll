; RUN: llc -mtriple=pi32v2 -mcpu=r3 -verify-machineinstrs %s -o - | FileCheck %s

; Wrapping and saturating atomicrmw operations have no __sync_* runtime helper
; and expand to a cmpxchg loop calling __sync_val_compare_and_swap_*.

; CHECK-LABEL: uinc_i8:
; CHECK: call __sync_val_compare_and_swap_1
define i8 @uinc_i8(ptr %p, i8 %v) {
  %r = atomicrmw uinc_wrap ptr %p, i8 %v seq_cst
  ret i8 %r
}

; CHECK-LABEL: udec_i16:
; CHECK: call __sync_val_compare_and_swap_2
define i16 @udec_i16(ptr %p, i16 %v) {
  %r = atomicrmw udec_wrap ptr %p, i16 %v seq_cst
  ret i16 %r
}

; CHECK-LABEL: usub_cond_i32:
; CHECK: call __sync_val_compare_and_swap_4
define i32 @usub_cond_i32(ptr %p, i32 %v) {
  %r = atomicrmw usub_cond ptr %p, i32 %v seq_cst
  ret i32 %r
}

; CHECK-LABEL: usub_sat_i32:
; CHECK: call __sync_val_compare_and_swap_4
define i32 @usub_sat_i32(ptr %p, i32 %v) {
  %r = atomicrmw usub_sat ptr %p, i32 %v seq_cst
  ret i32 %r
}

; CHECK-LABEL: uinc_i64:
; CHECK: call __atomic_compare_exchange_8
define i64 @uinc_i64(ptr %p, i64 %v) {
  %r = atomicrmw uinc_wrap ptr %p, i64 %v seq_cst
  ret i64 %r
}
