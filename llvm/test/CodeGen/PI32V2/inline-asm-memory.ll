; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O0 -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -filetype=obj < %s -o /dev/null
;
; An inline asm memory operand is [rN+0]. It used to stop the compiler
; ("Could not match memory address").

@g = global i32 0

; CHECK-LABEL: load_global:
; CHECK:       r[[A:[0-9]+]] = g
; CHECK:       r{{[0-9]+}} = [r[[A]]+0]
define i32 @load_global() {
  %r = call i32 asm "$0 = $1", "=r,*m"(ptr elementtype(i32) @g)
  ret i32 %r
}

; CHECK-LABEL: store_ptr:
; CHECK:       [r{{[0-9]+}}+0] = r{{[0-9]+}}
define void @store_ptr(ptr %p, i32 %v) {
  call void asm "$0 = $1", "=*m,r"(ptr elementtype(i32) %p, i32 %v)
  ret void
}

; a byte, at an offset: the address is computed first
; CHECK-LABEL: load_byte:
; CHECK:       r{{[0-9]+}} = b[r{{[0-9]+}}+0] (u)
define i32 @load_byte(ptr %p) {
  %q = getelementptr i8, ptr %p, i32 5
  %r = call i32 asm "$0 = b$1 (u)", "=r,*m"(ptr elementtype(i8) %q)
  ret i32 %r
}

; CHECK-LABEL: stack_slot:
; CHECK:       [r{{[0-9]+}}+0] = r{{[0-9]+}}
; CHECK:       r{{[0-9]+}} = [r{{[0-9]+}}+0]
define i32 @stack_slot(i32 %v) {
  %s = alloca i32
  call void asm sideeffect "$0 = $1", "=*m,r"(ptr elementtype(i32) %s, i32 %v)
  %r = call i32 asm sideeffect "$0 = $1", "=r,*m"(ptr elementtype(i32) %s)
  ret i32 %r
}

; the other memory constraints
; CHECK-LABEL: other_codes:
; CHECK:       o [r{{[0-9]+}}+0]
; CHECK:       V [r{{[0-9]+}}+0]
define void @other_codes(ptr %p) {
  call void asm sideeffect "; o $0", "*o"(ptr elementtype(i32) %p)
  call void asm sideeffect "; V $0", "*V"(ptr elementtype(i32) %p)
  ret void
}
