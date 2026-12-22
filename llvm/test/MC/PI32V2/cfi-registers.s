# RUN: llvm-mc -triple pi32v2 %s | FileCheck %s
# RUN: llvm-mc -triple pi32v2 -filetype=obj %s -o - | llvm-dwarfdump --debug-frame - | FileCheck %s --check-prefix=OBJ
# RUN: not llvm-mc -triple pi32v2 --defsym BAD=1 %s 2>&1 | FileCheck %s --check-prefix=ERR

# The call-frame directives take registers by name.

.cfi_sections .debug_frame
f:
  .cfi_startproc
  rts
  .cfi_def_cfa_offset 16
# CHECK:      .cfi_offset rets, -4
# CHECK-NEXT: .cfi_offset r15, -8
# CHECK-NEXT: .cfi_offset r5, -12
# OBJ: CFA=SP{{$}}
# OBJ: CFA=SP+16: R5=[CFA-12], R15=[CFA-8], RETS=[CFA-4]
  .cfi_offset rets, -4
  .cfi_offset r15, -8
  .cfi_offset 5, -12
  rts
# CHECK:      .cfi_def_cfa r7, 8
# CHECK-NEXT: .cfi_restore r15
# CHECK-NEXT: .cfi_undefined rets
# OBJ: CFA=R7+8: R5=[CFA-12], RETS=undefined
  .cfi_def_cfa r7, 8
  .cfi_restore r15
  .cfi_undefined rets
  rts
# CHECK:      .cfi_def_cfa_register sp
# OBJ: CFA=SP+8
  .cfi_def_cfa_register sp
  rts
.ifdef BAD
# ERR: [[#@LINE+1]]:{{[0-9]+}}: error: expected a register: r0-r15, sp or rets
  .cfi_offset r16, -4
# ERR: [[#@LINE+1]]:{{[0-9]+}}: error: expected a register: r0-r15, sp or rets
  .cfi_offset psr, -4
# ERR: [[#@LINE+1]]:{{[0-9]+}}: error: expected a register: r0-r15, sp or rets
  .cfi_offset r00, -4
.endif
  .cfi_endproc
