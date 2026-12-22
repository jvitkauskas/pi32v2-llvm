# REQUIRES: pi32v2
# RUN: llvm-mc -filetype=obj -triple=pi32v2 %s -o %t.o
# RUN: ld.lld -e f -Ttext=0x10000 --eh-frame-hdr %t.o -o %t
# RUN: llvm-dwarfdump --eh-frame %t | FileCheck %s
# RUN: llvm-readobj --unwind %t | FileCheck %s --check-prefix=HDR

## There is no PC-relative relocation for data: .eh_frame has the addresses
## themselves (DW_EH_PE_absptr), as JieLi's compiler writes it.

# CHECK: Augmentation data: 00
# CHECK: FDE {{.*}} pc=00010002...00010004

# HDR: initial_location: 0x10002

.text
nop
.globl f
f:
  .cfi_startproc
  rts
  .cfi_endproc
