// The C and C++ libraries of the toolchain's package: their headers, and for a CPU with the floating point unit the
// archives in lib/fpu before the common ones.

// RUN: %clangxx --target=pi32v2 -nostartfiles -### %s --sysroot=%S/Inputs/pi32v2-sysroot 2>&1 \
// RUN:   | FileCheck %s --check-prefixes=CHECK,SOFT
// RUN: %clangxx --target=pi32v2 -nostartfiles -### %s --sysroot=%S/Inputs/pi32v2-sysroot -mcpu=generic 2>&1 \
// RUN:   | FileCheck %s --check-prefixes=CHECK,SOFT
// RUN: %clangxx --target=pi32v2 -nostartfiles -### %s --sysroot=%S/Inputs/pi32v2-sysroot -mcpu=ac791n 2>&1 \
// RUN:   | FileCheck %s --check-prefixes=CHECK,FPU
// RUN: %clangxx --target=pi32v2 -nostartfiles -### %s --sysroot=%S/Inputs/pi32v2-sysroot -mcpu=r3 2>&1 \
// RUN:   | FileCheck %s --check-prefixes=CHECK,FPU
// RUN: %clang --target=pi32v2 -nostartfiles -### %s --sysroot=%S/Inputs -mcpu=r3 2>&1 \
// RUN:   | FileCheck %s --check-prefix=NONE

// CHECK: "-internal-isystem" "[[SYSROOT:[^"]*pi32v2-sysroot]]{{/|\\\\}}include{{/|\\\\}}c++{{/|\\\\}}v1"
// CHECK-SAME: "-internal-isystem" "[[SYSROOT]]{{/|\\\\}}include"
// CHECK: "{{[^"]*}}ld.lld{{(.exe)?}}"
// SOFT-NOT: fpu
// FPU-SAME: "-L[[SYSROOT]]{{/|\\\\}}lib{{/|\\\\}}fpu"
// CHECK-SAME: "-L[[SYSROOT]]{{/|\\\\}}lib"
// CHECK-SAME: "-lc++" "-lm"
// CHECK-SAME: "-lc"

// NONE-NOT: fpu
