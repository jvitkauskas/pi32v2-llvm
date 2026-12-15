//===-- PI32V2Div64Prepare.cpp - 64-bit divisions by 32-bit divisors ------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// A 64-bit division (or remainder) whose divisor fits in 32 bits is the
// div.u.ppr / div.s.ppr instruction (PI32V2TargetLowering::ReplaceNodeResults),
// but instruction selection sees one basic block: a divisor extended from 32
// bits in another block looks like any 64-bit value, and the division becomes
// a __udivdi3 call (code that links no runtime fails). Value tracking sees the
// whole function: where it proves the divisor fits, the extension is made
// again right before the division.
//
// The same for a 64-bit multiply whose operands both fit in 32 bits, the
// one-instruction 32x32->64 multiply (SMUL_LOHI or UMUL_LOHI). Instruction
// selection looks for it by the operands' sign or zero bits, and finds them
// only where the extension is in sight: not for a factor computed in another
// block (a coefficient before a loop), nor for a zext nneg beside a sext.
// Without it the multiply is three hardware multiplies (a 64x64 product from
// 32-bit halves). (A factor that is a 64-bit shift by a constant is the pair
// shift's business: PI32V2TargetLowering::ReplaceNodeResults.)
//
//===----------------------------------------------------------------------===//

#include "PI32V2.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Analysis/ValueTracking.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Instructions.h"
#include "llvm/Pass.h"
#include "llvm/Support/KnownBits.h"

using namespace llvm;

namespace {
class PI32V2Div64Prepare : public FunctionPass {
public:
  static char ID;
  PI32V2Div64Prepare() : FunctionPass(ID) {}
  StringRef getPassName() const override {
    return "PI32V2 64-bit division and multiply by 32-bit operands";
  }
  bool runOnFunction(Function &F) override;
};
} // namespace

char PI32V2Div64Prepare::ID = 0;

FunctionPass *llvm::createPI32V2Div64PreparePass() {
  return new PI32V2Div64Prepare();
}

// Both operands of a 64-bit multiply extended from 32 bits right before it,
// sign- or zero-extended, where value tracking proves that they fit: the one
// multiply of 32x32->64. A constant is left as it is (instruction selection
// sees its bits), and an operand already extended the same way too.
static bool prepareMul(BinaryOperator *BO, const DataLayout &DL) {
  Value *Ops[2] = {BO->getOperand(0), BO->getOperand(1)};
  bool Signed = all_of(Ops, [&](Value *V) {
    return ComputeNumSignBits(V, DL, nullptr, BO) >= 33;
  });
  if (!Signed && !all_of(Ops, [&](Value *V) {
        return computeKnownBits(V, DL, nullptr, BO).countMinLeadingZeros() >=
               32;
      }))
    return false;
  bool Changed = false;
  IRBuilder<> B(BO);
  for (unsigned K = 0; K < 2; ++K) {
    Value *V = Ops[K];
    if (isa<Constant>(V))
      continue;
    // (a zext nneg is not a sign extension to instruction selection)
    if (Signed ? isa<SExtInst>(V)
               : isa<ZExtInst>(V) && !cast<ZExtInst>(V)->hasNonNeg())
      continue;
    Value *T = B.CreateTrunc(V, B.getInt32Ty());
    BO->setOperand(K, Signed ? B.CreateSExt(T, B.getInt64Ty())
                             : B.CreateZExt(T, B.getInt64Ty()));
    Changed = true;
  }
  return Changed;
}

bool PI32V2Div64Prepare::runOnFunction(Function &F) {
  bool Changed = false;
  const DataLayout &DL = F.getDataLayout();
  for (BasicBlock &BB : F)
    for (Instruction &I : BB) {
      auto *BO = dyn_cast<BinaryOperator>(&I);
      if (!BO || !BO->getType()->isIntegerTy(64))
        continue;
      unsigned Opc = BO->getOpcode();
      if (Opc == Instruction::Mul) {
        Changed |= prepareMul(BO, DL);
        continue;
      }
      bool Signed = Opc == Instruction::SDiv || Opc == Instruction::SRem;
      if (!Signed && Opc != Instruction::UDiv && Opc != Instruction::URem)
        continue;
      Value *D = BO->getOperand(1);
      // already plain to instruction selection (but a zero-extended divisor
      // of a signed division must be seen to be non-negative: x / zext(y)
      // with y known non-negative, which value tracking knows and the block
      // by itself may not, is the hardware divide with the sign extension)
      if (isa<Constant>(D) || isa<SExtInst>(D) || (isa<ZExtInst>(D) && !Signed))
        continue;
      bool Fits =
          Signed ? ComputeNumSignBits(D, DL, nullptr, BO) >= 33
                 : computeKnownBits(D, DL, nullptr, BO).countMinLeadingZeros() >= 32;
      if (!Fits)
        continue;
      IRBuilder<> B(BO);
      Value *T = B.CreateTrunc(D, B.getInt32Ty());
      Value *E = Signed ? B.CreateSExt(T, B.getInt64Ty())
                        : B.CreateZExt(T, B.getInt64Ty());
      BO->setOperand(1, E);
      Changed = true;
    }
  return Changed;
}
