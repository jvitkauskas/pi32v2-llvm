//===-- PI32V2TargetTransformInfo.h - PI32V2 cost model ---------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// What constants cost: a constant past 16 bits is a 6-byte li, so constant
// hoisting keeps one in a register and reaches its neighbours as offsets
// (register addresses such as 0x11C00 and 0x11C08 become [r+0] and [r+8], as
// JieLi's compiler makes them).
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_PI32V2_PI32V2TARGETTRANSFORMINFO_H
#define LLVM_LIB_TARGET_PI32V2_PI32V2TARGETTRANSFORMINFO_H

#include "MCTargetDesc/PI32V2BaseInfo.h"
#include "PI32V2Subtarget.h"
#include "PI32V2TargetMachine.h"
#include "llvm/Analysis/CFG.h"
#include "llvm/Analysis/LoopInfo.h"
#include "llvm/Analysis/TargetTransformInfo.h"
#include "llvm/Analysis/ValueTracking.h"
#include "llvm/CodeGen/BasicTTIImpl.h"
#include "llvm/Support/MathExtras.h"
#include <algorithm>

namespace llvm {
class PI32V2TTIImpl final : public BasicTTIImplBase<PI32V2TTIImpl> {
  using BaseT = BasicTTIImplBase<PI32V2TTIImpl>;
  using TTI = TargetTransformInfo;
  friend BaseT;

  const PI32V2Subtarget *ST;
  const PI32V2TargetLowering *TLI;

  const PI32V2Subtarget *getST() const { return ST; }
  const PI32V2TargetLowering *getTLI() const { return TLI; }

public:
  explicit PI32V2TTIImpl(const PI32V2TargetMachine *TM, const Function &F)
      : BaseT(TM, F.getDataLayout()), ST(TM->getSubtargetImpl(F)),
        TLI(ST->getTargetLowering()) {}

  // Optimizing for speed, a call whose cost does not show: it runs at most once
  // for each run of its caller, or the callee has a loop of its own. There a
  // third of LLVM's threshold will do (75 for 225). A callee used once is still
  // inlined, as its own copy goes away, and so is one the source says to.
  static bool isCheapCall(const CallBase &CB) {
    const Function *Callee = CB.getCalledFunction();
    if (!Callee || Callee->isDeclaration() ||
        CB.hasFnAttr(Attribute::InlineHint) ||
        (Callee->hasOneUse() && Callee->isDiscardableIfUnused()))
      return false;
    SmallVector<std::pair<const BasicBlock *, const BasicBlock *>, 4> Loops;
    FindFunctionBackedges(*Callee, Loops);
    if (!Loops.empty())
      return true;
    // (a caller with many blocks counts as looping)
    const BasicBlock *BB = CB.getParent();
    SmallVector<BasicBlock *, 8> Next;
    for (const BasicBlock *S : successors(BB))
      Next.push_back(const_cast<BasicBlock *>(S));
    return Next.empty() || !isPotentiallyReachableFromMany(Next, BB, nullptr);
  }

  // A call here is a 2- or 4-byte instruction and a push of rets, so
  // optimizing for size, a function is inlined only when that is about free
  // (LLVM's -Os threshold, 50, is about 10 instructions; this makes it 10).
  // (The hook's unsigned result is added to the inliner's int threshold
  // before its bonuses; -40 wraps to that subtraction, as it would in C++20.)
  unsigned adjustInliningThreshold(const CallBase *CB) const override {
    const Function *Caller = CB->getCaller();
    bool Size = Caller && Caller->hasOptSize() && !Caller->hasMinSize();
    if (!Size)
      return Caller && !Caller->hasOptSize() && isCheapCall(*CB)
                 ? static_cast<unsigned>(-150)
                 : 0;

    // Expose small address calculations to the caller's bounds and memory
    // optimizations. Keep the generic -Os allowance for pure, terminating
    // local helpers with at most three direct uses (two extra copies), so
    // that their out-of-line body can disappear. Shared or escaping helpers
    // keep the stricter size policy, as do inline hints and minsize callers.
    const Function *Callee = CB->getCalledFunction();
    bool SmallAddressHelper =
        Callee && Callee->hasLocalLinkage() && !Callee->hasNUsesOrMore(4) &&
        !Callee->hasAddressTaken() && Callee->getReturnType()->isPointerTy() &&
        Callee->doesNotAccessMemory() && Callee->willReturn() &&
        !Callee->hasFnAttribute(Attribute::InlineHint);
    return SmallAddressHelper ? 0 : static_cast<unsigned>(-40);
  }

  // Keep a source-level inline hint from duplicating large helpers in size
  // optimized functions. Calls are cheap on PI32V2; the generic hint threshold
  // admits helpers that are much larger than their call and argument setup.
  // Keep the adjustment modest so that hints still help hot size-mode code.
  // minsize already ignores hints, and ordinary -O2 keeps the generic policy.
  int adjustInlineHintThreshold(const CallBase *CB, int Threshold) const override {
    const Function *Caller = CB->getCaller();
    return Caller && Caller->hasOptSize() ? std::min(Threshold, 300) : Threshold;
  }

  // Removing a sole local callee saves its call/return and argument setup even
  // on a cold path. Prefer this when optimizing the caller for size, without
  // raising the cold threshold or encouraging duplication of shared helpers.
  bool useColdLastCallToStaticBonus(const CallBase &CB) const override {
    return CB.getCaller()->hasOptSize();
  }

  // What inlining saves by removing a call: little here (a 2- or 4-byte call),
  // LLVM's default (25, five instructions) inlines helpers like a GPIO write
  // into every caller. 5 is the best for m-bootloader at -Oz (LTO).
  unsigned getInlineCallPenalty(const Function *F, const CallBase &Call,
                                unsigned DefaultCallPenalty) const override {
    return F && F->hasOptSize() ? 5 : DefaultCallPenalty;
  }

  // Loads and stores with the base stepped after them ([b++=n]), for size.
  // For speed only in an inner loop over a single array: a pointer stepped
  // for each access is a register for each array, where one index and the
  // bases do (Ripple's audio loops spilled them).
  TTI::AddressingModeKind
  getPreferredAddressingMode(const Loop *L, ScalarEvolution *SE) const override {
    if (L->getHeader()->getParent()->hasOptSize())
      return TTI::AMK_PostIndexed;
    if (!L->isInnermost())
      return TTI::AMK_None;
    const Value *Array = nullptr;
    for (const BasicBlock *BB : L->blocks())
      for (const Instruction &I : *BB) {
        const Value *P = getLoadStorePointerOperand(&I);
        if (!P || L->isLoopInvariant(P))
          continue;
        const Value *Obj = getUnderlyingObject(P);
        if (Array && Obj != Array)
          return TTI::AMK_None;
        Array = Obj;
      }
    return TTI::AMK_PostIndexed;
  }

  // Unrolled copies cost code and save only the loop's branch: five sixths of
  // LLVM's limit. Over 609 firmware sources that is 2.3 % less code at -O2, and
  // on the FM-1 the LOOM-8 synthesizer's audio code was fastest with it: at two
  // thirds some of its loops took 2-3 % longer. A loop that wants more has the
  // pragma, which this leaves alone.
  void getUnrollingPreferences(Loop *L, ScalarEvolution &SE,
                               TTI::UnrollingPreferences &UP,
                               OptimizationRemarkEmitter *ORE) const override {
    BaseT::getUnrollingPreferences(L, SE, UP, ORE);
    UP.Threshold = UP.Threshold * 5 / 6;
  }

  // The loop optimizer sees the modes the instructions have; CodeGenPrepare
  // (through the lowering) also takes a far offset from a base register.
  bool isLegalAddressingMode(Type *Ty, GlobalValue *BaseGV, int64_t BaseOffset,
                             bool HasBaseReg, int64_t Scale, unsigned AddrSpace,
                             Instruction *I = nullptr,
                             int64_t ScalableOffset = 0) const override {
    TargetLoweringBase::AddrMode AM;
    AM.BaseGV = BaseGV;
    AM.BaseOffs = BaseOffset;
    AM.HasBaseReg = HasBaseReg;
    AM.Scale = Scale;
    return getTLI()->isExactAddressingMode(DL, AM, Ty);
  }

  InstructionCost getScalingFactorCost(Type *Ty, GlobalValue *BaseGV,
                                       StackOffset BaseOffset, bool HasBaseReg,
                                       int64_t Scale,
                                       unsigned AddrSpace) const override {
    return isLegalAddressingMode(Ty, BaseGV, BaseOffset.getFixed(), HasBaseReg,
                                 Scale, AddrSpace)
               ? 0
               : InstructionCost::getInvalid();
  }

  // Constant hoisting may share a base only when the offset is a single
  // add. Otherwise it can introduce a second large constant and a register
  // add in place of a single immediate move.
  bool isLegalAddImmediate(int64_t V) const override {
    if (isInt<14>(V))
      return true;
    if (!isInt<32>(V))
      return false;
    uint32_t U = uint32_t(V);
    return PI32V2::modImmRawFor(U).has_value() ||
           PI32V2::modImmRawFor(uint32_t(-U)).has_value();
  }

  InstructionCost
  getCastInstrCost(unsigned Opcode, Type *Dst, Type *Src,
                   TTI::CastContextHint CCH, TTI::TargetCostKind CostKind,
                   const Instruction *I = nullptr) const override {
    // Hardware float conversions (itof/utof/ftoi/ftou) are 4-byte, multi-cycle
    // instructions: keep SimplifyCFG from speculating both arms of a branch.
    if (ST->hasFPRev1() && (Dst->isFloatTy() || Src->isFloatTy())) {
      switch (Opcode) {
      case Instruction::SIToFP:
      case Instruction::UIToFP:
      case Instruction::FPToSI:
      case Instruction::FPToUI:
        return 2 * TTI::TCC_Basic;
      default:
        break;
      }
    }
    return BaseT::getCastInstrCost(Opcode, Dst, Src, CCH, CostKind, I);
  }

  InstructionCost getArithmeticInstrCost(
      unsigned Opcode, Type *Ty, TTI::TargetCostKind CostKind,
      TTI::OperandValueInfo Op1Info = {TTI::OK_AnyValue, TTI::OP_None},
      TTI::OperandValueInfo Op2Info = {TTI::OK_AnyValue, TTI::OP_None},
      ArrayRef<const Value *> Args = {},
      const Instruction *CxtI = nullptr) const override {
    // Hardware float divide is multi-cycle: avoid speculating across branches
    // without inflating fadd/fsub/fmul loop-unroll costs in DSP kernels.
    if (ST->hasFPRev1() && Ty->isFloatTy() && Opcode == Instruction::FDiv)
      return 4 * TTI::TCC_Basic;
    return BaseT::getArithmeticInstrCost(Opcode, Ty, CostKind, Op1Info, Op2Info,
                                         Args, CxtI);
  }

  InstructionCost getIntImmCost(const APInt &Imm, Type *Ty,
                                TTI::TargetCostKind CostKind) const override {
    unsigned Bits = Ty->getPrimitiveSizeInBits();
    if (Bits == 0 || Bits > 32 || Imm.isZero())
      return TTI::TCC_Free;
    if (isInt<16>(Imm.getSExtValue()))
      return TTI::TCC_Basic;
    return 2 * TTI::TCC_Basic; // li.u32
  }

  // Only an address is worth keeping in a register for its neighbours (a
  // register address in a load or store, or a pointer made from it); any other
  // constant goes with its instruction, or is loaded where it is used, so the
  // hoisting pass does not rebase it on an unrelated one.
  InstructionCost
  getIntImmCostInst(unsigned Opc, unsigned Idx, const APInt &Imm, Type *Ty,
                    TTI::TargetCostKind CostKind,
                    Instruction *Inst = nullptr) const override {
    int64_t V = Imm.getBitWidth() <= 64 ? Imm.getSExtValue() : 0;
    switch (Opc) {
    case Instruction::Load:
    case Instruction::Store:
    case Instruction::IntToPtr:
    case Instruction::GetElementPtr:
      return getIntImmCost(Imm, Ty, CostKind);
    case Instruction::Add:
    case Instruction::Sub:
      // an offset past what the add takes, often an address (0x50000 +
      // p * 64 + k): neighbours become the same base plus k
      if (isLegalAddImmediate(V))
        return TTI::TCC_Free;
      return getIntImmCost(Imm, Ty, CostKind);
    default:
      return TTI::TCC_Free;
    }
  }

  InstructionCost
  getIntImmCostIntrin(Intrinsic::ID IID, unsigned Idx, const APInt &Imm,
                      Type *Ty, TTI::TargetCostKind CostKind) const override {
    return getIntImmCost(Imm, Ty, CostKind);
  }
};
} // namespace llvm

#endif
