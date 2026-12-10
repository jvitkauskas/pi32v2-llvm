//===-- PI32V2ExpandPairFrame.cpp - pair spills and reloads ---------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// A register pair is spilled and reloaded as one instruction while it is a
// virtual register (LDP_FI, STP_FI: PI32V2InstrInfo::storeRegToStackSlot),
// because the register allocator's spiller accounts for one instruction per
// spill or reload. This pass, the first after register allocation, makes
// them the two word accesses of the pair's halves, the low word first:
//
//   $r1_r0 = LDP_FI %stack.0, 0   ->   $r0 = LDW_FI %stack.0, 0
//                                      $r1 = LDW_FI %stack.0, 4
//
// which is what the spiller's two instructions were after rewriting, so the
// passes after it (PI32V2SizeReduce, frame index elimination) see what they
// did before.
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/PI32V2MCTargetDesc.h"
#include "PI32V2.h"
#include "PI32V2InstrInfo.h"
#include "PI32V2Subtarget.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"

using namespace llvm;

#define DEBUG_TYPE "pi32v2-expand-pair-frame"

namespace {
class PI32V2ExpandPairFrame : public MachineFunctionPass {
public:
  static char ID;
  PI32V2ExpandPairFrame() : MachineFunctionPass(ID) {}
  bool runOnMachineFunction(MachineFunction &MF) override;
  StringRef getPassName() const override {
    return "PI32V2 pair spills and reloads";
  }
  MachineFunctionProperties getRequiredProperties() const override {
    return MachineFunctionProperties().setNoVRegs();
  }
  void getAnalysisUsage(AnalysisUsage &AU) const override {
    AU.setPreservesCFG();
    MachineFunctionPass::getAnalysisUsage(AU);
  }
};
} // namespace

char PI32V2ExpandPairFrame::ID = 0;

INITIALIZE_PASS(PI32V2ExpandPairFrame, DEBUG_TYPE,
                "PI32V2 pair spills and reloads", false, false)

FunctionPass *llvm::createPI32V2ExpandPairFramePass() {
  return new PI32V2ExpandPairFrame();
}

bool PI32V2ExpandPairFrame::runOnMachineFunction(MachineFunction &MF) {
  const PI32V2Subtarget &STI = MF.getSubtarget<PI32V2Subtarget>();
  const PI32V2InstrInfo &TII = *STI.getInstrInfo();
  const TargetRegisterInfo &TRI = *STI.getRegisterInfo();
  bool Changed = false;
  for (MachineBasicBlock &MBB : MF) {
    for (MachineInstr &MI : make_early_inc_range(MBB)) {
      unsigned Opc = MI.getOpcode();
      if (Opc != PI32V2::LDP_FI && Opc != PI32V2::STP_FI)
        continue;
      bool Store = Opc == PI32V2::STP_FI;
      const MachineOperand &RegOp = MI.getOperand(0);
      Register Pair = RegOp.getReg();
      int FI = MI.getOperand(1).getIndex();
      int64_t Off = MI.getOperand(2).getImm();
      MachineMemOperand *MMO =
          MI.memoperands_empty() ? nullptr : *MI.memoperands_begin();
      for (unsigned K = 0; K < 2; ++K) {
        Register Half =
            TRI.getSubReg(Pair, K ? PI32V2::sub_hi : PI32V2::sub_lo);
        MachineInstrBuilder B =
            BuildMI(MBB, MI, MI.getDebugLoc(),
                    TII.get(Store ? PI32V2::STW_FI : PI32V2::LDW_FI));
        RegState Flags = getRenamableRegState(RegOp.isRenamable());
        if (Store)
          Flags = Flags | getUndefRegState(RegOp.isUndef());
        else
          Flags = Flags | RegState::Define | getDeadRegState(RegOp.isDead());
        B.addReg(Half, Flags).addFrameIndex(FI).addImm(Off + 4 * K);
        if (MMO)
          B.addMemOperand(MF.getMachineMemOperand(MMO, 4 * K, LLT::scalar(32)));
        B.setMIFlags(MI.getFlags());
        // The pair as a whole: read by both stores (a half may be defined
        // only by the pair's implicit-def, which VirtRegRewriter adds for an
        // undef sub-register def; the pair read keeps that def alive) and
        // killed by the second, defined by the second load.
        if (Store)
          B.addReg(Pair, RegState::Implicit |
                             getKillRegState(K == 1 && RegOp.isKill()) |
                             getUndefRegState(RegOp.isUndef()));
        else if (K == 1)
          B.addReg(Pair, RegState::ImplicitDefine |
                             getDeadRegState(RegOp.isDead()));
      }
      MI.eraseFromParent();
      Changed = true;
    }
  }
  return Changed;
}
