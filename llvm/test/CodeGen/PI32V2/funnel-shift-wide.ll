; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O0 -verify-machineinstrs < %s | FileCheck %s
;
; Splitting these leaves word shifts with a 64-bit amount, which used to stop
; the compiler ("unexpected operation to lower").

; CHECK-LABEL: fshl96:
; CHECK:       call __umodti3
; CHECK:       .size fshl96
define i96 @fshl96(i96 %n) {
  %r = call i96 @llvm.fshl.i96(i96 1, i96 1, i96 %n)
  ret i96 %r
}

; CHECK-LABEL: fshr65:
; CHECK:       call __umodti3
; CHECK:       .size fshr65
define i65 @fshr65(i65 %n) {
  %r = call i65 @llvm.fshr.i65(i65 3, i65 5, i65 %n)
  ret i65 %r
}
