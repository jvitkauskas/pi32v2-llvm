; RUN: split-file %s %t
; RUN: not llc -mtriple=pi32v2 -O2 -emulated-tls=0 < %t/tls.ll -o /dev/null 2>&1 | FileCheck --check-prefix=TLS %t/tls.ll
; RUN: not llc -mtriple=pi32v2 -O2 < %t/tp.ll -o /dev/null 2>&1 | FileCheck --check-prefix=TP %t/tp.ll
;
; Errors, not crashes.

;--- tls.ll
; TLS: error: {{.*}}in function f {{.*}}: thread-local storage other than emulated TLS
@x = thread_local global i32 5
define ptr @f() {
  %p = call ptr @llvm.threadlocal.address.p0(ptr @x)
  ret ptr %p
}

;--- tp.ll
; TP: error: {{.*}}in function f {{.*}}: the thread pointer
define ptr @f() {
  %p = call ptr @llvm.thread.pointer.p0()
  ret ptr %p
}
