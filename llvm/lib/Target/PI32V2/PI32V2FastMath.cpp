//===-- PI32V2FastMath.cpp - Approximate functions by copex --------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Where the code allows approximate functions (the afn flag: -fapprox-func,
// -ffast-math), a float sine, exponential, ... is a call of __copex_sinf and
// so on, which use the CPU's CORDIC instruction and take a quarter to a tenth
// of the C library's time. They are in the runtime that the driver links
// (compiler-rt/lib/builtins/pi32v2/fastmath.c), take every argument that the C
// functions take, and give up the last few bits of the result.
//
// A call that sets errno stays: clang makes intrinsics of these functions with
// -fno-math-errno (part of -ffast-math) only.
//
//===----------------------------------------------------------------------===//

#include "PI32V2.h"
#include "PI32V2Subtarget.h"
#include "PI32V2TargetMachine.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Analysis/TargetLibraryInfo.h"
#include "llvm/CodeGen/TargetPassConfig.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/InstIterator.h"
#include "llvm/IR/IntrinsicInst.h"
#include "llvm/IR/Module.h"
#include "llvm/Pass.h"

using namespace llvm;

namespace {
class PI32V2FastMath : public FunctionPass {
public:
  static char ID;
  PI32V2FastMath() : FunctionPass(ID) {}
  StringRef getPassName() const override {
    return "PI32V2 approximate functions";
  }
  void getAnalysisUsage(AnalysisUsage &AU) const override {
    AU.addRequired<TargetPassConfig>();
    AU.addRequired<TargetLibraryInfoWrapperPass>();
    AU.setPreservesCFG();
  }
  bool runOnFunction(Function &F) override;
};
} // namespace

char PI32V2FastMath::ID = 0;

FunctionPass *llvm::createPI32V2FastMathPass() { return new PI32V2FastMath(); }

// The function for the one that CI calls, or an empty name.
static StringRef fastFunction(const CallInst &CI,
                              const TargetLibraryInfo &TLI) {
  switch (CI.getIntrinsicID()) {
  case Intrinsic::sin:
    return "__copex_sinf";
  case Intrinsic::cos:
    return "__copex_cosf";
  case Intrinsic::tan:
    return "__copex_tanf";
  case Intrinsic::exp:
    return "__copex_expf";
  case Intrinsic::exp2:
    return "__copex_exp2f";
  case Intrinsic::exp10:
    return "__copex_exp10f";
  case Intrinsic::log:
    return "__copex_logf";
  case Intrinsic::log2:
    return "__copex_log2f";
  case Intrinsic::log10:
    return "__copex_log10f";
  case Intrinsic::pow:
    return "__copex_powf";
  case Intrinsic::tanh:
    return "__copex_tanhf";
  case Intrinsic::sqrt:
    return "__copex_sqrtf";
  case Intrinsic::atan2:
    return "__copex_atan2f";
  case Intrinsic::not_intrinsic:
    break;
  default:
    return "";
  }
  // no intrinsic for it
  LibFunc Func;
  if (TLI.getLibFunc(CI, Func) && Func == LibFunc_hypotf &&
      CI.doesNotAccessMemory())
    return "__copex_hypotf";
  return "";
}

bool PI32V2FastMath::runOnFunction(Function &F) {
  const auto &TM = getAnalysis<TargetPassConfig>().getTM<PI32V2TargetMachine>();
  // The runtime helpers use floating-point instructions as well as copex.
  const auto *ST = TM.getSubtargetImpl(F);
  if (!ST->hasFPRev1() || !ST->hasCOPEX())
    return false;
  const TargetLibraryInfo &TLI =
      getAnalysis<TargetLibraryInfoWrapperPass>().getTLI(F);
  bool Changed = false;
  for (Instruction &I : make_early_inc_range(instructions(F))) {
    auto *CI = dyn_cast<CallInst>(&I);
    if (!CI || !CI->getType()->isFloatTy() || !CI->hasApproxFunc())
      continue;
    StringRef Name = fastFunction(*CI, TLI);
    if (Name.empty())
      continue;
    IRBuilder<> B(CI);
    FunctionCallee Fast =
        F.getParent()->getOrInsertFunction(Name, CI->getFunctionType());
    SmallVector<Value *, 2> Args(CI->args());
    CallInst *New = B.CreateCall(Fast, Args);
    New->copyFastMathFlags(CI);
    New->setTailCallKind(CI->isTailCall() ? CallInst::TCK_Tail
                                          : CallInst::TCK_None);
    New->setDoesNotAccessMemory();
    New->setDoesNotThrow();
    New->takeName(CI);
    CI->replaceAllUsesWith(New);
    CI->eraseFromParent();
    Changed = true;
  }
  return Changed;
}
