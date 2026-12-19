# REQUIRES: pi32v2
# RUN: split-file %s %t
# RUN: llvm-mc -filetype=obj -triple=pi32v2 %t/ok.s -o %t/ok.o
# RUN: llvm-mc -filetype=obj -triple=pi32v2 %t/defs.s -o %t/defs.o
# RUN: ld.lld %t/ok.o %t/defs.o -o %t/ok
# RUN: llvm-objdump -s -j .data %t/ok | FileCheck %s
#
# RUN: llvm-mc -filetype=obj -triple=pi32v2 %t/bad8_hi.s -o %t/bad8_hi.o
# RUN: not ld.lld %t/bad8_hi.o %t/defs.o -o /dev/null 2>&1 | FileCheck %s --check-prefix=ERR8_HI
# RUN: llvm-mc -filetype=obj -triple=pi32v2 %t/bad8_lo.s -o %t/bad8_lo.o
# RUN: not ld.lld %t/bad8_lo.o %t/defs.o -o /dev/null 2>&1 | FileCheck %s --check-prefix=ERR8_LO
# RUN: llvm-mc -filetype=obj -triple=pi32v2 %t/bad16_hi.s -o %t/bad16_hi.o
# RUN: not ld.lld %t/bad16_hi.o %t/defs.o -o /dev/null 2>&1 | FileCheck %s --check-prefix=ERR16_HI
# RUN: llvm-mc -filetype=obj -triple=pi32v2 %t/bad16_lo.s -o %t/bad16_lo.o
# RUN: not ld.lld %t/bad16_lo.o %t/defs.o -o /dev/null 2>&1 | FileCheck %s --check-prefix=ERR16_LO

# R_PI32V2_ABS8 and R_PI32V2_ABS16 accept both signed and unsigned values
# ([-128, 255] and [-32768, 65535]) and reject values outside those ranges.

# CHECK: Contents of section .data:
# CHECK-NEXT: {{[0-9a-f]+}} 80c8ff00 80409cff ff
# ERR8_HI: relocation R_PI32V2_ABS8 out of range: 256 is not in [-128, 255]
# ERR8_LO: relocation R_PI32V2_ABS8 out of range: -129 is not in [-128, 255]
# ERR16_HI: relocation R_PI32V2_ABS16 out of range: 65536 is not in [-32768, 65535]
# ERR16_LO: relocation R_PI32V2_ABS16 out of range: -32769 is not in [-32768, 65535]

#--- defs.s
.globl s8_min, u8_mid, u8_max, s8_bad, u8_bad
.globl s16_min, u16_mid, u16_max, s16_bad, u16_bad
.set s8_min, -128
.set u8_mid, 200
.set u8_max, 255
.set s8_bad, -129
.set u8_bad, 256
.set s16_min, -32768
.set u16_mid, 40000
.set u16_max, 65535
.set s16_bad, -32769
.set u16_bad, 65536

#--- ok.s
.globl _start
_start:
  rts
.data
  .byte s8_min
  .byte u8_mid
  .byte u8_max
  .short s16_min
  .short u16_mid
  .short u16_max

#--- bad8_hi.s
.globl _start
_start:
  rts
.data
  .byte u8_bad

#--- bad8_lo.s
.globl _start
_start:
  rts
.data
  .byte s8_bad

#--- bad16_hi.s
.globl _start
_start:
  rts
.data
  .short u16_bad

#--- bad16_lo.s
.globl _start
_start:
  rts
.data
  .short s16_bad
