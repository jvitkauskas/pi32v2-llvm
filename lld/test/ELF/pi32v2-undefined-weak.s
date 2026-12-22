# REQUIRES: pi32v2
## A branch to an undefined weak symbol goes to the next instruction: it cannot reach address 0. An address is 0.

# RUN: llvm-mc -filetype=obj -triple=pi32v2 %s -o %t.o
# RUN: ld.lld -Ttext=0x2000120 %t.o -o %t
# RUN: llvm-objdump -d --no-show-raw-insn %t | FileCheck %s

# CHECK-LABEL: <_start>:
# CHECK-NEXT:  2000120: r0 = 0
# CHECK-NEXT:  2000126: if (r0 == 0) goto 4 <_start+0xc>
# CHECK-NEXT:  2000128: call 0 <_start+0xc>
# CHECK-NEXT:  200012c: goto 0 <_start+0x10>
# CHECK-NEXT:  2000130: rts

  .weak missing
  .hidden missing_hidden
  .weak missing_hidden
  .globl _start
_start:
  r0 = missing
  if (r0 == 0) goto 1f
  call missing
1:
  goto missing_hidden
  rts
