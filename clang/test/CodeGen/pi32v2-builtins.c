// RUN: %clang_cc1 -triple pi32v2 -O1 -emit-llvm -o - %s | FileCheck %s
// REQUIRES: pi32v2-registered-target
// JieLi's __builtin_pi32v2_*: bit operations as generic IR, the rest as the
// instruction.

// CHECK-LABEL: @clz(
// CHECK: call {{.*}}i32 @llvm.ctlz.i32(i32 %a, i1 false)
int clz(int a) { return __builtin_pi32v2_clz(a); }

// CHECK-LABEL: @rev8(
// CHECK: call i32 @llvm.bswap.i32(i32 %a)
int rev8(int a) { return __builtin_pi32v2_rev8(a); }

// CHECK-LABEL: @field(
// CHECK: lshr i32 %a, 4
// CHECK: and i32 {{.*}}, 255
int field(int a) { return __builtin_pi32v2_uextra(a, 4, 8); }

// CHECK-LABEL: @irq_off(
// CHECK: call void asm sideeffect "cli", "~{memory}"()
void irq_off(void) { __builtin_pi32v2_cli(); }

// CHECK-LABEL: @flush(
// CHECK: call void asm sideeffect "flush [$0]", "r,~{memory}"(i32 %a)
void flush(int a) { __builtin_pi32v2_flush(a); }

// CHECK-LABEL: @uextra_neg(
// CHECK: ret i32 0
int uextra_neg(int a) { return __builtin_pi32v2_uextra(a, 0, -1); }

// CHECK-LABEL: @sextra_neg(
// CHECK: ret i32 0
int sextra_neg(int a) { return __builtin_pi32v2_sextra(a, -1, 8); }

// CHECK-LABEL: @uextra_wide(
// CHECK: lshr i32 %a, 4
// CHECK-NOT: and
int uextra_wide(int a) { return __builtin_pi32v2_uextra(a, 4, 40); }

// The registers a landing pad gets the exception and the selector in.
// CHECK-LABEL: @eh_regno0(
// CHECK: ret i32 0
int eh_regno0(void) { return __builtin_eh_return_data_regno(0); }

// CHECK-LABEL: @eh_regno1(
// CHECK: ret i32 1
int eh_regno1(void) { return __builtin_eh_return_data_regno(1); }

// CHECK-LABEL: @eh_regno2(
// CHECK: ret i32 -1
int eh_regno2(void) { return __builtin_eh_return_data_regno(2); }
