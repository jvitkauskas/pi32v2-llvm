//===-- PI32V2TargetMachine.cpp - PI32V2 target machine -------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "PI32V2TargetMachine.h"
#include "PI32V2FreezeReturns.h"
#include "PI32V2TargetTransformInfo.h"
#include "PI32V2.h"
#include "PI32V2MachineFunctionInfo.h"
#include "PI32V2MachineScheduler.h"
#include "PI32V2TargetObjectFile.h"
#include "TargetInfo/PI32V2TargetInfo.h"
#include "llvm/CodeGen/MachineScheduler.h"
#include "llvm/CodeGen/Passes.h"
#include "llvm/CodeGen/TargetLoweringObjectFileImpl.h"
#include "llvm/CodeGen/TargetPassConfig.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/PassRegistry.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/Compiler.h"

using namespace llvm;

// JieLi's compiler's option, in words: the merged block's size is at most
// N * 4 bytes (N at most 127, the reach of a word access's offset; JieLi's
// default 127). Ours is 255 bytes when it is not given, which measures
// smaller than 508 (a byte access reaches 255).
static cl::opt<unsigned>
    MergeMaxOffset("pi32v2-merge-max-offset", cl::Hidden,
                   cl::desc("Set maximum offset for global merge pass (in "
                            "words, as JieLi's compiler takes it)"));

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void LLVMInitializePI32V2Target() {
  RegisterTargetMachine<PI32V2TargetMachine> X(getThePI32V2Target());
  PassRegistry &PR = *PassRegistry::getPassRegistry();
  initializePI32V2AsmPrinterPass(PR);
  initializePI32V2FrameInfoPass(PR);
  initializePI32V2IfBlocksPass(PR);
  initializePI32V2SizeReducePass(PR);
  initializePI32V2ExpandPairFramePass(PR);
  initializePI32V2PacketizePass(PR);
  initializePI32V2DAGToDAGISelLegacyPass(PR);
  // Loop rotation with header duplication also at minsize (-Oz): it saves
  // bytes here (m-bootloader 1.2: 72 on the SMK-37, 52 on the FM-1), in clang
  // and in the linker's LTO alike. LoopRotation's own option, left alone when
  // given; it is process-wide (the toolchain is built for this target only).
  auto &Opts = cl::getRegisteredOptions();
  auto It = Opts.find("enable-loop-header-duplication-at-minsize");
  if (It != Opts.end() && !It->second->getNumOccurrences())
    if (auto *O = static_cast<cl::opt<bool> *>(It->second))
      *O = true;
}

PI32V2TargetMachine::PI32V2TargetMachine(const Target &T, const Triple &TT,
                                         StringRef CPU, StringRef FS,
                                         const TargetOptions &Options,
                                         std::optional<Reloc::Model> RM,
                                         std::optional<CodeModel::Model> CM,
                                         CodeGenOptLevel OL, bool JIT)
    : CodeGenTargetMachineImpl(T, TT.computeDataLayout(), TT, CPU, FS, Options,
                               RM.value_or(Reloc::Static),
                               getEffectiveCodeModel(CM, CodeModel::Small), OL),
      TLOF(std::make_unique<PI32V2TargetObjectFile>()) {
  initAsmInfo();
  // The machine outliner (PI32V2InstrInfo.cpp), when asked for with
  // -enable-machine-outliner: not by default, so that code stays as it was.
  setMachineOutliner(true);
  setSupportsDefaultOutlining(false);
}

PI32V2TargetMachine::~PI32V2TargetMachine() = default;

const PI32V2Subtarget *
PI32V2TargetMachine::getSubtargetImpl(const Function &F) const {
  Attribute CPUAttr = F.getFnAttribute("target-cpu");
  Attribute FSAttr = F.getFnAttribute("target-features");
  std::string CPU =
      CPUAttr.isValid() ? CPUAttr.getValueAsString().str() : TargetCPU;
  std::string FS =
      FSAttr.isValid() ? FSAttr.getValueAsString().str() : TargetFS;
  auto &I = SubtargetMap[CPU + FS];
  if (!I)
    I = std::make_unique<PI32V2Subtarget>(TargetTriple, CPU, FS, *this);
  return I.get();
}

TargetTransformInfo
PI32V2TargetMachine::getTargetTransformInfo(const Function &F) const {
  return TargetTransformInfo(std::make_unique<PI32V2TTIImpl>(this, F));
}

MachineFunctionInfo *PI32V2TargetMachine::createMachineFunctionInfo(
    BumpPtrAllocator &Allocator, const Function &F,
    const TargetSubtargetInfo *STI) const {
  return PI32V2MachineFunctionInfo::create<PI32V2MachineFunctionInfo>(Allocator,
                                                                      F, STI);
}

namespace {
// The machine scheduler for speed only: measured on an SMK-37 running Ripple's
// audio code from RAM, 0.5 % to 7 % faster (macro-string 12.5 % -> 7.6 % behind
// JieLi's compiler); a function optimized for size keeps the order the DAG
// gave it (the reordering made the size benchmark 0.15 % larger).
class PI32V2SchedLive : public ScheduleDAGMILive {
public:
  using ScheduleDAGMILive::ScheduleDAGMILive;
  void schedule() override {
    if (!MF.getFunction().hasOptSize())
      ScheduleDAGMILive::schedule();
  }
};
} // namespace

ScheduleDAGInstrs *
PI32V2TargetMachine::createMachineScheduler(MachineSchedContext *C) const {
  ScheduleDAGMILive *DAG =
      new PI32V2SchedLive(C, std::make_unique<PI32V2SchedStrategy>(C));
  DAG->addMutation(createCopyConstrainDAGMutation(DAG->TII, DAG->TRI));
  return DAG;
}

namespace {
class PI32V2PassConfig : public TargetPassConfig {
public:
  PI32V2PassConfig(PI32V2TargetMachine &TM, PassManagerBase &PM)
      : TargetPassConfig(TM, PM) {}

  PI32V2TargetMachine &getPI32V2TargetMachine() const {
    return getTM<PI32V2TargetMachine>();
  }

  // Static globals in one block, reached from one address by offset
  // (JieLi's compiler makes .L_MergedGlobals too); 255: the reach of a byte
  // access's offset. Merged in the sets functions use together (as
  // -global-merge-ignore-single-use=false, which Optimist passes to JieLi's
  // compiler): 0.2 % smaller code over 13 firmwares than one block of every
  // global used with another.
  bool addPreISel() override {
    addPass(createPI32V2AlignAllocasPass());
    addPass(createPI32V2Div64PreparePass());
    if (getOptLevel() != CodeGenOptLevel::None)
      addPass(createGlobalMergePass(
          TM,
          MergeMaxOffset.getNumOccurrences()
              ? std::min<unsigned>(MergeMaxOffset, 127) * 4
              : 255,
          /*OnlyOptimizeForSize=*/false, /*MergeExternalByDefault=*/false,
          /*MergeConstantByDefault=*/false,
          /*MergeConstAggressiveByDefault=*/false,
          /*IgnoreSingleUseByDefault=*/false));
    return false;
  }

  void addIRPasses() override {
    addPass(createPI32V2FastMathPass());
    addPass(createAtomicExpandLegacyPass());
    TargetPassConfig::addIRPasses();
  }

  bool addInstSelector() override {
    addPass(createPI32V2ISelDag(getPI32V2TargetMachine(), getOptLevel()));
    return false;
  }

  // base register anchors for runs of far accesses (pre-increment).
  void addPreRegAlloc() override {
    if (getOptLevel() != CodeGenOptLevel::None)
      addPass(createPI32V2AnchorBasePass());
  }

  // The pair spill and reload pseudos become word accesses first, at every
  // optimization level.
  void addPostRegAlloc() override {
    addPass(createPI32V2ExpandPairFramePass());
    if (getOptLevel() != CodeGenOptLevel::None)
      addPass(createPI32V2SizeReducePass());
  }

  // if (...) { } blocks for short conditional code, on the final layout;
  // then instructions next to the loads and stores they go in parallel with.
  void addPreEmitPass2() override {
    if (getOptLevel() != CodeGenOptLevel::None) {
      addPass(createPI32V2DecBranchPass());
      addPass(createPI32V2SizeReducePass(/*LocalOnly=*/true));
      addPass(createPI32V2IfBlocksPass());
      addPass(createPI32V2PacketizePass());
    }
    // Last, on the final code: a conditional branch over more than 64 KB
    // becomes its inverse around a goto. The assembler picks the sizes, but
    // only up to what one instruction reaches.
    addPass(&BranchRelaxationPassID);
    // What a debugger needs for a call stack; adds no code.
    addPass(createPI32V2FrameInfoPass());
  }
};
} // namespace

// A function that falls off its end returns a frozen undef, not one the
// optimizer may take for undefined behaviour (PI32V2FreezeReturns.cpp): after
// the early simplification (SROA has made the undef), and at the start of the
// full LTO pipeline (JieLi's bitcode has it already), before IPSCCP.
void PI32V2TargetMachine::registerPassBuilderCallbacks(PassBuilder &PB) {
  PB.registerPipelineEarlySimplificationEPCallback(
      [](ModulePassManager &MPM, OptimizationLevel, ThinOrFullLTOPhase) {
        MPM.addPass(createModuleToFunctionPassAdaptor(PI32V2FreezeReturnsPass()));
      });
  PB.registerFullLinkTimeOptimizationEarlyEPCallback(
      [](ModulePassManager &MPM, OptimizationLevel) {
        MPM.addPass(createModuleToFunctionPassAdaptor(PI32V2FreezeReturnsPass()));
      });
}

TargetPassConfig *PI32V2TargetMachine::createPassConfig(PassManagerBase &PM) {
  return new PI32V2PassConfig(*this, PM);
}
