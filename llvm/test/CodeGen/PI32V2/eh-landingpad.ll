; RUN: llc -mtriple=pi32v2 -mcpu=r3 -verify-machineinstrs %s -o - | FileCheck %s

; Landing pads receive the exception pointer in r0 and selector in r1.

declare i32 @__gxx_personality_v0(...)
declare i32 @may_throw(i32)
declare ptr @__cxa_begin_catch(ptr)
declare void @__cxa_end_catch()

; CHECK-LABEL: catch_any:
; CHECK: .cfi_personality
; CHECK: .cfi_lsda
; CHECK: call may_throw
; CHECK: call __cxa_begin_catch
; CHECK: call __cxa_end_catch
define i32 @catch_any(i32 %x) personality ptr @__gxx_personality_v0 {
entry:
  %r = invoke i32 @may_throw(i32 %x)
          to label %ok unwind label %lpad
ok:
  ret i32 %r
lpad:
  %lp = landingpad { ptr, i32 }
          catch ptr null
  %exn = extractvalue { ptr, i32 } %lp, 0
  %sel = extractvalue { ptr, i32 } %lp, 1
  %c = call ptr @__cxa_begin_catch(ptr %exn)
  call void @__cxa_end_catch()
  ret i32 %sel
}
