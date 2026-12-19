; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s
;
; Thread-local variables are emulated, as in JieLi's compiler. They used to
; stop the compiler ("Cannot select: GlobalTLSAddress").

@x = thread_local global i32 5
@y = external thread_local global i32

; CHECK-LABEL: get_x:
; CHECK:       r0 = __emutls_v.x
; CHECK:       call __emutls_get_address
; CHECK:       r0 = [r0+0]
define i32 @get_x() {
  %p = call ptr @llvm.threadlocal.address.p0(ptr @x)
  %v = load i32, ptr %p
  ret i32 %v
}

; CHECK-LABEL: addr_y:
; CHECK:       r0 = __emutls_v.y
; CHECK:       __emutls_get_address
define ptr @addr_y() {
  %p = call ptr @llvm.threadlocal.address.p0(ptr @y)
  ret ptr %p
}

; CHECK-LABEL: __emutls_v.x:
; CHECK-NEXT:  .{{word|long}} 4
; CHECK-NEXT:  .{{word|long}} 4
; CHECK-NEXT:  .{{word|long}} 0
; CHECK-NEXT:  .{{word|long}} __emutls_t.x
; CHECK-LABEL: __emutls_t.x:
; CHECK-NEXT:  .{{word|long}} 5
