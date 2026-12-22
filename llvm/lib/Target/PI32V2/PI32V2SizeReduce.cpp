//===-- PI32V2SizeReduce.cpp - Recolor local physical live ranges --------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/PI32V2BaseInfo.h"
#include "MCTargetDesc/PI32V2MCTargetDesc.h"
#include "PI32V2.h"
#include "PI32V2InstrInfo.h"
#include "PI32V2Subtarget.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/CodeGen/LiveRegUnits.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/MC/MCInst.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/MathExtras.h"
#include <optional>

using namespace llvm;

#define DEBUG_TYPE "pi32v2-size-reduce"

static cl::opt<bool> EnableSizeReduce(
    "pi32v2-enable-size-reduce", cl::Hidden, cl::init(true),
    cl::desc("Recolor local PI32V2 live ranges for shorter encodings"));

static cl::opt<bool> EnableGlobalRecolor(
    "pi32v2-global-recolor", cl::Hidden, cl::init(true),
    cl::desc("Swap PI32V2 callee-saved register assignments for size"));

static cl::opt<bool> EnablePairRecolor(
    "pi32v2-pair-recolor", cl::Hidden, cl::init(true),
    cl::desc("Swap PI32V2 register pairs together with their scalar halves"));

static cl::opt<bool> EnablePseudoCosting(
    "pi32v2-recolor-pseudos", cl::Hidden, cl::init(true),
    cl::desc("Cost PI32V2 pseudo expansions during register recoloring"));

static cl::opt<bool> EnableCrossBlockRecolor(
    "pi32v2-crossblock-recolor", cl::Hidden, cl::init(true),
    cl::desc("Recolor connected PI32V2 physical live ranges without copies"));

static cl::opt<bool> EnableDyingSourceRecolor(
    "pi32v2-dying-source-recolor", cl::Hidden, cl::init(true),
    cl::desc("Reuse dying PI32V2 instruction inputs for compact encodings"));

static cl::opt<bool> EnableCopyRecolor(
    "pi32v2-copy-recolor", cl::Hidden, cl::init(true),
    cl::desc("Coalesce PI32V2 physical live ranges at scalar moves"));

static cl::opt<bool> EnableFineRecolor(
    "pi32v2-fine-recolor", cl::Hidden, cl::init(true),
    cl::desc("Split PI32V2 recoloring regions at independent definitions"));

static bool isScalarMove(const MachineInstr &MI) {
  return (MI.isCopy() || MI.getOpcode() == PI32V2::MOV_RR) &&
         MI.getNumOperands() == 2 &&
         PI32V2::GPRRegClass.contains(MI.getOperand(0).getReg()) &&
         PI32V2::GPRRegClass.contains(MI.getOperand(1).getReg());
}

// The increment pseudos' forms, as PI32V2AsmPrinter emits them: post-increment
// and pre-increment (base anchors) alike, so that their registers can be
// recolored and costed too.
static unsigned postOpcode(unsigned Opc, unsigned &Skip) {
  return PI32V2InstrInfo::postIncForm(Opc, Skip);
}

static bool isSelect(unsigned Opc) {
  switch (Opc) {
  case PI32V2::SELECT_CC: case PI32V2::SELECT_CC_RI:
  case PI32V2::SELECT_CC_RRI: case PI32V2::SELECT_CC_RII:
  case PI32V2::SELECT_AND: case PI32V2::SELECT_ANDI:
    return true;
  default:
    return false;
  }
}

// Before PEI, do not assume a particular stack offset. Only allow accesses
// proved to fit their SP form for every possible layout: its size does not
// depend on the value register. Include room for all saves, varargs and the
// emergency slot. Large frames and frame-pointer addressing stay excluded.
static bool isDirectSPAccess(const MachineInstr &MI,
                             const PI32V2RegisterInfo &TRI) {
  unsigned Scale, Max;
  switch (MI.getOpcode()) {
  case PI32V2::LDW_FI: case PI32V2::STW_FI:
    Scale = 4; Max = 4092; break;
  case PI32V2::LDHU_FI: case PI32V2::LDHS_FI: case PI32V2::STH_FI:
    Scale = 2; Max = 4094; break;
  case PI32V2::LDBU_FI: case PI32V2::LDBS_FI: case PI32V2::STB_FI:
    Scale = 1; Max = 4095; break;
  default:
    return false;
  }
  const MachineFunction &MF = *MI.getMF();
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  if (TRI.getFrameRegister(MF) != PI32V2::SP)
    return false;
  int FI = MI.getOperand(1).getIndex();
  int64_t Disp = MI.getOperand(2).getImm();
  if (Disp < 0 || Disp % Scale || MFI.getObjectAlign(FI) < Align(Scale))
    return false;
  int64_t Extra = 0;
  if (MFI.isFixedObjectIndex(FI)) {
    Extra = MFI.getObjectOffset(FI);
    if (Extra < 0 || Extra % Scale)
      return false;
  } else if (Disp > MFI.getObjectSize(FI))
    return false;
  return MFI.estimateStackSize(MF) + 128 + Extra + Disp <= Max;
}

static bool isCostedPseudo(const MachineInstr &MI,
                           const PI32V2RegisterInfo &TRI) {
  unsigned Skip;
  return MI.isCopy() ||
         (EnablePseudoCosting && (isSelect(MI.getOpcode()) ||
                                 postOpcode(MI.getOpcode(), Skip) ||
                                 isDirectSPAccess(MI, TRI)));
}

// A pair permutation must rename every scalar half and every full pair in
// operands, debug locations and live-ins. Never separate allocated partners.
static Register mapRegister(Register R, Register From, Register To, bool Swap,
                            const TargetRegisterInfo &TRI) {
  if (!From)
    return R;
  if (R == From)
    return To;
  if (Swap && R == To)
    return From;
  if (PI32V2::GPRPairRegClass.contains(From))
    for (unsigned Sub : {PI32V2::sub_lo, PI32V2::sub_hi}) {
      Register F = TRI.getSubReg(From, Sub), T = TRI.getSubReg(To, Sub);
      if (R == F)
        return T;
      if (Swap && R == T)
        return F;
    }
  return R;
}

namespace {
class PI32V2SizeReduce : public MachineFunctionPass {
  enum Stage { All, Global, Local } RunStage;
public:
  static char ID;
  PI32V2SizeReduce() : MachineFunctionPass(ID), RunStage(All) {}
  explicit PI32V2SizeReduce(bool LocalOnly)
      : MachineFunctionPass(ID), RunStage(LocalOnly ? Local : Global) {}
  StringRef getPassName() const override { return "PI32V2 size reduction"; }
  MachineFunctionProperties getRequiredProperties() const override {
    return MachineFunctionProperties().setNoVRegs().setTracksLiveness();
  }
  void getAnalysisUsage(AnalysisUsage &AU) const override {
    AU.setPreservesCFG();
    MachineFunctionPass::getAnalysisUsage(AU);
  }
  bool runOnMachineFunction(MachineFunction &MF) override;

private:
  const PI32V2InstrInfo *TII = nullptr;
  const PI32V2RegisterInfo *TRI = nullptr;
  // The registers an outlined function wrote as it was outlined. The code
  // that reaches it counts on all others being left alone, r0-r3 too.
  std::optional<LiveRegUnits> OutlinedWrites;
  bool mayWrite(MCRegister R) const {
    return !OutlinedWrites || !OutlinedWrites->available(R);
  }
  unsigned encodedSize(const MachineInstr &MI, Register From = Register(),
                       Register To = Register(), bool Swap = false) const;
  bool recolorCalleeSaved(MachineFunction &MF);
  bool recolorRegions(MachineFunction &MF);
  bool recolorSegments(MachineFunction &MF);
  Register recolor(MachineInstr &Def, Register From, const LiveRegUnits &Live,
                   const LiveRegUnits &LiveOut);
};
} // namespace

char PI32V2SizeReduce::ID = 0;

INITIALIZE_PASS(PI32V2SizeReduce, DEBUG_TYPE, "PI32V2 size reduction", false, false)

FunctionPass *llvm::createPI32V2SizeReducePass(bool LocalOnly) {
  return new PI32V2SizeReduce(LocalOnly);
}

// Use the emitter's compression rules, including the exact register-dependent
// parts of SELECT and post-increment expansion. Direct SP accesses and COPY
// have invariant size; other uncosted pseudos cannot participate in a swap.
unsigned PI32V2SizeReduce::encodedSize(const MachineInstr &MI, Register From,
                                     Register To, bool Swap) const {
  if (MI.isInlineAsm() || MI.isDebugInstr())
    return 0;
  if (isScalarMove(MI))
    return EnableCopyRecolor &&
                   mapRegister(MI.getOperand(0).getReg(), From, To, Swap, *TRI) ==
                       mapRegister(MI.getOperand(1).getReg(), From, To, Swap, *TRI)
               ? 0 : 2;
  MCInst Inst;
  unsigned Skip = ~0u;
  unsigned Post = postOpcode(MI.getOpcode(), Skip);
  if (MI.isPseudo()) {
    if (isSelect(MI.getOpcode())) {
      Register Dst = mapRegister(MI.getOperand(0).getReg(), From, To, Swap, *TRI);
      if (MI.getOperand(3).isReg())
        return Dst == mapRegister(MI.getOperand(3).getReg(), From, To, Swap, *TRI)
                   ? 0 : 6; // four-byte opener and two-byte scalar move
      Inst.setOpcode(PI32V2::LI_S16);
      Inst.addOperand(MCOperand::createReg(Dst));
      Inst.addOperand(MCOperand::createImm(MI.getOperand(3).getImm()));
      PI32V2::compressInst(Inst, *TII, *TRI);
      return 4 + TII->get(Inst.getOpcode()).getSize();
    }
    if (!Post)
      return 0; // COPY and direct SP accesses have invariant size.
  }
  Inst.setOpcode(Post ? Post : MI.getOpcode());
  for (const MachineOperand &MO : MI.explicit_operands()) {
    if (Post && MO.getOperandNo() == Skip)
      continue;
    if (MO.isReg()) {
      Register R = mapRegister(MO.getReg(), From, To, Swap, *TRI);
      Inst.addOperand(MCOperand::createReg(R));
    } else if (MO.isImm())
      Inst.addOperand(MCOperand::createImm(MO.getImm()));
    else
      return MI.getDesc().getSize();
  }
  PI32V2::compressInst(Inst, *TII, *TRI);
  return TII->get(Inst.getOpcode()).getSize();
}

bool PI32V2SizeReduce::recolorCalleeSaved(MachineFunction &MF) {
  bool Changed = false;
  unsigned FirstSaved = MF.getFunction().hasFnAttribute("interrupt") ? 0 : 4;
  auto SaveSize = [](unsigned Mask) {
    // The push and pop each use two bytes for a contiguous range, four for
    // a sparse mask. Interrupts can also save caller-saved registers.
    if (!Mask)
      return 0;
    if (Mask & 15) {
      for (unsigned K = 0; K != 4; ++K)
        if (Mask == (15u & ~((1u << K) - 1)))
          return 4;
      return 8;
    }
    return isPowerOf2_32((Mask | 15) + 1) ? 4 : 8;
  };
  SmallVector<std::pair<Register, Register>, 40> Candidates;
  for (unsigned L = 4; L != 8; ++L)
    for (unsigned H = 8; H != 16; ++H)
      Candidates.emplace_back(PI32V2::R0 + L, PI32V2::R0 + H);
  if (EnablePairRecolor)
    for (Register L : {PI32V2::R5_R4, PI32V2::R7_R6})
      for (Register H : {PI32V2::R9_R8, PI32V2::R11_R10,
                         PI32V2::R13_R12, PI32V2::R15_R14})
        Candidates.emplace_back(L, H);

  for (unsigned Round = 0; Round != 4; ++Round) {
    unsigned Used = 0;
    unsigned Saved = TRI->getFrameRegister(MF) == PI32V2::R7 ? 1 << 7 : 0;
    SmallVector<std::pair<MachineInstr *, unsigned>, 64> Instructions;
    for (MachineBasicBlock &MBB : MF)
      for (MachineInstr &MI : MBB) {
        if (MI.isDebugInstr())
          continue;
        Instructions.emplace_back(&MI, encodedSize(MI));
        for (const MachineOperand &MO : MI.operands())
          for (unsigned N = FirstSaved; N != 16; ++N) {
            Register R = PI32V2::R0 + N;
            if (MO.isRegMask() && MO.clobbersPhysReg(R)) {
              Used |= 1 << N;
              Saved |= 1 << N;
            } else if (MO.isReg() && MO.getReg() &&
                       TRI->regsOverlap(MO.getReg(), R)) {
              Used |= 1 << N;
              if (MO.isDef())
                Saved |= 1 << N;
            }
          }
      }

    int BestSaving = 0;
    Register BestLow, BestHigh;
    for (auto [L, H] : Candidates) {
      auto Replace = [&](Register R) {
        return mapRegister(R, H, L, true, *TRI);
      };
      unsigned Mask = 0, HighMask = 0, NewSaved = 0;
      bool Legal = true;
      for (unsigned N = 0; N != 16; ++N) {
        Register R = PI32V2::R0 + N;
        Register New = Replace(R);
        if (R != New) {
          Mask |= 1 << N;
          if (N >= 8)
            HighMask |= 1 << N;
          if (MF.getRegInfo().isReserved(R))
            Legal = false;
        }
        if (Saved & (1 << N))
          NewSaved |= 1 << TRI->getEncodingValue(New);
      }
      if (!Legal || !(Used & HighMask))
        continue;
      for (auto LI : MF.front().liveins())
        for (unsigned N = 4; N != 16; ++N)
          if ((Mask & (1 << N)) &&
              TRI->regsOverlap(LI.PhysReg, PI32V2::R0 + N))
            Legal = false;
      int Saving = SaveSize(Saved) - SaveSize(NewSaved);
      for (MachineBasicBlock &MBB : MF) {
        for (MachineInstr &MI : MBB) {
          for (const MachineOperand &MO : MI.operands()) {
            if (MO.isRegMask()) {
              for (unsigned N = 4; N != 16; ++N)
                if ((Mask & (1 << N)) &&
                    MO.clobbersPhysReg(PI32V2::R0 + N))
                  Legal = false;
              continue;
            }
            if (!MO.isReg() || !MO.getReg())
              continue;
            Register Old = MO.getReg(), New = Replace(Old);
            bool Overlaps = TRI->regsOverlap(Old, L) ||
                            TRI->regsOverlap(Old, H);
            if (!Overlaps)
              continue;
            // Scalar swaps cannot rewrite full pairs, even debug locations.
            if (Old == New) {
              Legal = false;
              break;
            }
            if (MI.isDebugInstr())
              continue;
            if (!MO.isRenamable() || MO.isImplicit() || MO.getSubReg() ||
                MI.isInlineAsm() ||
                (MI.isPseudo() && !isCostedPseudo(MI, *TRI))) {
              Legal = false;
              break;
            }
            const TargetRegisterClass *RC =
                TII->getRegClass(MI.getDesc(), MO.getOperandNo());
            if (RC && !RC->contains(New)) {
              Legal = false;
              break;
            }
          }
          if (!Legal)
            break;
        }
        if (!Legal)
          break;
      }
      if (!Legal)
        continue;
      for (auto [MI, Size] : Instructions) {
        Saving += int(Size) - int(encodedSize(*MI, H, L, true));
        // Branch relaxation may need a long form anyway: charge for moving
        // a short zero compare high, but do not assume the reverse saves.
        if ((MI->getOpcode() == PI32V2::BEQ_RI ||
             MI->getOpcode() == PI32V2::BNE_RI ||
             MI->getOpcode() == PI32V2::BEQ_RI_L ||
             MI->getOpcode() == PI32V2::BNE_RI_L) &&
            PI32V2::GPRLoRegClass.contains(MI->getOperand(0).getReg()) &&
            PI32V2::GPRHiRegClass.contains(
                Replace(MI->getOperand(0).getReg())) &&
            MI->getOperand(1).isImm() && MI->getOperand(1).getImm() == 0)
          Saving -= 2;
      }
      if (Saving > BestSaving) {
        BestSaving = Saving;
        BestLow = L;
        BestHigh = H;
      }
    }
    if (!BestLow)
      break;
    auto Replace = [&](Register R) {
      return mapRegister(R, BestHigh, BestLow, true, *TRI);
    };
    for (MachineBasicBlock &MBB : MF) {
      for (MachineInstr &MI : MBB)
        for (MachineOperand &MO : MI.operands())
          if (MO.isReg() && Replace(MO.getReg()) != MO.getReg()) {
            bool Renamable = MO.isRenamable();
            MO.setReg(Replace(MO.getReg()));
            MO.setIsRenamable(Renamable);
          }
      std::vector<MachineBasicBlock::RegisterMaskPair> OldLiveIns;
      MBB.clearLiveIns(OldLiveIns);
      for (auto LI : OldLiveIns)
        MBB.addLiveIn(Replace(LI.PhysReg), LI.LaneMask);
      MBB.sortUniqueLiveIns();
    }
    Changed = true;
  }
  return Changed;
}

Register PI32V2SizeReduce::recolor(MachineInstr &Def, Register From,
                                 const LiveRegUnits &Live,
                                 const LiveRegUnits &LiveOut) {
  MachineBasicBlock &MBB = *Def.getParent();
  MachineFunction &MF = *MBB.getParent();
  MachineRegisterInfo &MRI = MF.getRegInfo();
  // This pass only changes values defined locally. A read/modify/write at the
  // start would require changing the incoming value too.
  if (Def.readsRegister(From, TRI))
    return Register();

  auto Begin = Def.getIterator(), End = std::next(Begin);
  // Include dependent read/modify/writes, stopping before an independent def.
  for (; End != MBB.end(); ++End)
    if (!End->isDebugInstr() && End->modifiesRegister(From, TRI) &&
        !End->readsRegister(From, TRI))
      break;
  if (End == MBB.end() && !LiveOut.available(From))
    return Register();

  auto Last = Begin;
  for (auto I = Begin; I != End; ++I) {
    if (I->isDebugInstr())
      continue;
    for (const MachineOperand &MO : I->operands()) {
      if (!MO.isReg() || !MO.getReg() || !TRI->regsOverlap(MO.getReg(), From))
        continue;
      // Do not split register pairs, change ABI registers, or violate fixed
      // instruction constraints. All operands of this local value must agree.
      if (MO.getReg() != From || !MO.isRenamable() || MO.getSubReg() ||
          MO.isImplicit() || I->isInlineAsm())
        return Register();
      Last = I;
    }
  }
  End = std::next(Last);

  LiveRegUnits Before = Live;
  Before.stepBackward(Def);
  LiveRegUnits Touched(*TRI);
  Register CopyOut = EnableCopyRecolor && isScalarMove(*Last) &&
                             Last->getOperand(1).getReg() == From
                         ? Last->getOperand(0).getReg() : Register();
  unsigned OldSize = 0;
  for (auto I = Begin; I != End; ++I) {
    if (!I->isDebugInstr() && (!EnableDyingSourceRecolor || I != Begin)) {
      // The final move can be made redundant by keeping the value in its
      // destination throughout the interval. Its source is checked below;
      // exclude only its output from the touched-register set.
      if (I == Last && CopyOut) {
        for (const MachineOperand &MO : I->operands())
          if (MO.isReg() && MO.isUse())
            Touched.addReg(MO.getReg());
      } else
        Touched.accumulate(*I);
    }
    OldSize += encodedSize(*I);
  }

  Register Best;
  unsigned BestSize = OldSize;
  for (MCPhysReg R : PI32V2::GPRRegClass) {
    if (!EnableDyingSourceRecolor && !PI32V2::GPRLoRegClass.contains(R))
      continue;
    if (R == From || MRI.isReserved(R) || !Touched.available(R) || !mayWrite(R))
      continue;
    if (EnableDyingSourceRecolor) {
      // A normal definition writes after its inputs have been read. Reuse a
      // dying source, even if it is high: += and *= can encode every GPR.
      // Other definitions and early-clobber outputs must remain disjoint.
      if (!Live.available(R) || Def.modifiesRegister(R, TRI) ||
          (Def.readsRegister(R, TRI) &&
           any_of(Def.operands(), [&](const MachineOperand &MO) {
             return MO.isReg() && MO.isDef() && MO.getReg() == From &&
                    MO.isEarlyClobber();
           })))
        continue;
    } else if (!Before.available(R))
      continue;
    // Late recoloring must use the actual save set, including caller-saved
    // registers in interrupt handlers. Early invocations have flexible saves.
    if (R >= PI32V2::R4 || MF.getFunction().hasFnAttribute("interrupt")) {
      if (RunStage == Local) {
        if (none_of(MF.getFrameInfo().getCalleeSavedInfo(),
                    [&](const CalleeSavedInfo &CSI) {
                      return TRI->regsOverlap(CSI.getReg(), R);
                    }))
          continue;
      } else if (!MRI.isPhysRegUsed(R))
        continue;
    }
    bool Legal = true;
    unsigned Size = 0;
    for (auto I = Begin; I != End && Legal; ++I) {
      if (!I->isDebugInstr()) {
        for (const MachineOperand &MO : I->explicit_operands()) {
          if (!MO.isReg() || MO.getReg() != From)
            continue;
          const TargetRegisterClass *RC =
              TII->getRegClass(I->getDesc(), MO.getOperandNo());
          if (RC && !RC->contains(R)) {
            Legal = false;
            break;
          }
        }
      }
      Size += encodedSize(*I, From, Register(R));
    }
    if (Legal && Size < BestSize) {
      Best = R;
      BestSize = Size;
    }
  }
  if (!Best)
    return Register();
  for (auto I = Begin; I != End; ++I)
    for (MachineOperand &MO : I->operands())
      if (MO.isReg() && MO.getReg() == From) {
        bool Renamable = MO.isRenamable();
        MO.setReg(Best);
        MO.setIsRenamable(Renamable);
      }
  return Best;
}

// Rename a register throughout a connected region of blocks. Every live-in
// edge stays inside the region, and the destination must be dead and untouched
// in every block. This deliberately avoids live-range splitting and copies.
bool PI32V2SizeReduce::recolorRegions(MachineFunction &MF) {
  bool Changed = false;
  auto IsLiveIn = [&](const MachineBasicBlock &MBB, Register R) {
    return any_of(MBB.liveins(), [&](auto LI) {
      return TRI->regsOverlap(LI.PhysReg, R);
    });
  };
  for (Register From : PI32V2::GPRHiRegClass) {
    SmallPtrSet<MachineBasicBlock *, 32> Seen;
    for (MachineBasicBlock &Start : MF) {
      if (Seen.contains(&Start))
        continue;
      SmallVector<MachineBasicBlock *, 16> Region{&Start};
      Seen.insert(&Start);
      for (unsigned I = 0; I != Region.size(); ++I) {
        MachineBasicBlock &B = *Region[I];
        auto Add = [&](MachineBasicBlock *Next) {
          if (Seen.insert(Next).second)
            Region.push_back(Next);
        };
        for (MachineBasicBlock *Succ : B.successors())
          if (IsLiveIn(*Succ, From))
            Add(Succ);
        if (IsLiveIn(B, From))
          for (MachineBasicBlock *Pred : B.predecessors())
            Add(Pred);
      }
      if (is_contained(Region, &MF.front()) && IsLiveIn(MF.front(), From))
        continue;
      SmallVector<MachineOperand *, 32> Operands;
      LiveRegUnits Unavailable(*TRI);
      unsigned OldSize = 0;
      bool Legal = true;
      for (MachineBasicBlock *B : Region) {
        for (auto LI : B->liveins())
          if (Register(LI.PhysReg) != From &&
              TRI->regsOverlap(LI.PhysReg, From))
            Legal = false;
        Unavailable.addLiveIns(*B);
        Unavailable.addLiveOuts(*B);
        for (MachineInstr &MI : *B) {
          if (!MI.isDebugInstr())
            Unavailable.accumulate(MI);
          bool Affected = false;
          for (MachineOperand &MO : MI.operands()) {
            if (MO.isRegMask() && MO.clobbersPhysReg(From))
              Legal = false;
            if (!MO.isReg() || !MO.getReg() ||
                !TRI->regsOverlap(MO.getReg(), From))
              continue;
            if (MO.getReg() != From ||
                (!MI.isDebugInstr() &&
                 (!MO.isRenamable() || MO.isImplicit() || MO.getSubReg() ||
                  MI.isInlineAsm() ||
                  (MI.isPseudo() && !isCostedPseudo(MI, *TRI)))))
              Legal = false;
            Operands.push_back(&MO);
            Affected = true;
          }
          if (Affected)
            OldSize += encodedSize(MI);
        }
      }
      if (!Legal || Operands.empty())
        continue;
      Register Best;
      unsigned BestSize = OldSize;
      for (Register To : PI32V2::GPRLoRegClass) {
        if (MF.getRegInfo().isReserved(To) || !Unavailable.available(To) ||
            !mayWrite(To))
          continue;
        if ((To >= PI32V2::R4 ||
             MF.getFunction().hasFnAttribute("interrupt")) &&
            none_of(MF.getFrameInfo().getCalleeSavedInfo(),
                    [&](const CalleeSavedInfo &CSI) {
                      return TRI->regsOverlap(CSI.getReg(), To);
                    }))
          continue;
        bool Fits = true;
        SmallPtrSet<MachineInstr *, 32> Instructions;
        unsigned Size = 0;
        for (MachineOperand *MO : Operands) {
          MachineInstr &MI = *MO->getParent();
          if (!MI.isDebugInstr()) {
            const TargetRegisterClass *RC =
                TII->getRegClass(MI.getDesc(), MO->getOperandNo());
            if (RC && !RC->contains(To)) {
              Fits = false;
              break;
            }
          }
          if (Instructions.insert(&MI).second)
            Size += encodedSize(MI, From, To);
        }
        if (Fits && Size < BestSize) {
          Best = To;
          BestSize = Size;
        }
      }
      if (!Best)
        continue;
      for (MachineOperand *MO : Operands) {
        bool Renamable = MO->isRenamable();
        MO->setReg(Best);
        MO->setIsRenamable(Renamable);
      }
      for (MachineBasicBlock *B : Region) {
        std::vector<MachineBasicBlock::RegisterMaskPair> OldLiveIns;
        B->clearLiveIns(OldLiveIns);
        for (auto LI : OldLiveIns)
          B->addLiveIn(Register(LI.PhysReg) == From ? Best : Register(LI.PhysReg),
                       LI.LaneMask);
        B->sortUniqueLiveIns();
      }
      Changed = true;
    }
  }
  return Changed;
}

// A physical register can hold unrelated values in the same block, including
// the incoming callee-save value and later local values. Connect individual
// lifetimes across CFG edges, rather than joining every use in each block.
// No edge copies or new definitions are needed.
bool PI32V2SizeReduce::recolorSegments(MachineFunction &MF) {
  struct Segment {
    MachineBasicBlock *Block;
    MachineBasicBlock::iterator Begin, End;
    SmallVector<MachineOperand *, 8> Operands;
    bool Incoming, Legal = true;
    unsigned Available = 255, Parent;
    Segment(MachineBasicBlock &B, MachineBasicBlock::iterator I, bool In,
            unsigned N)
        : Block(&B), Begin(I), End(I), Incoming(In), Parent(N) {}
  };
  bool Changed = false;
  auto IsLiveIn = [&](const MachineBasicBlock &B, Register R) {
    return any_of(B.liveins(), [&](auto LI) {
      return TRI->regsOverlap(LI.PhysReg, R);
    });
  };
  for (Register From : PI32V2::GPRHiRegClass) {
    SmallVector<Segment, 32> Segments;
    DenseMap<MachineBasicBlock *, SmallVector<unsigned, 4>> InBlock;
    DenseMap<MachineBasicBlock *, unsigned> Entry, Exit;
    for (MachineBasicBlock &B : MF) {
      std::optional<unsigned> Active;
      auto Start = [&](MachineBasicBlock::iterator I, bool In) {
        unsigned N = Segments.size();
        Segments.emplace_back(B, I, In, N);
        InBlock[&B].push_back(N);
        Active = N;
        return N;
      };
      if (IsLiveIn(B, From)) {
        unsigned N = Start(B.begin(), true);
        Entry[&B] = N;
        if (&B == &MF.front() ||
            any_of(B.liveins(), [&](auto LI) {
              return Register(LI.PhysReg) != From &&
                     TRI->regsOverlap(LI.PhysReg, From);
            }))
          Segments[N].Legal = false;
      }
      for (MachineInstr &MI : B) {
        if (!MI.isDebugInstr() && MI.modifiesRegister(From, TRI) &&
            !MI.readsRegister(From, TRI))
          Active.reset();
        for (MachineOperand &MO : MI.operands()) {
          if (!MO.isReg() || !MO.getReg() ||
              !TRI->regsOverlap(MO.getReg(), From))
            continue;
          if (!Active) {
            if (MI.isDebugInstr())
              continue;
            unsigned N = Start(MI.getIterator(), false);
            // A use without a local definition or live-in is not a value
            // whose location this pass can prove.
            if (MI.readsRegister(From, TRI))
              Segments[N].Legal = false;
          }
          Segment &S = Segments[*Active];
          S.End = std::next(MI.getIterator());
          S.Operands.push_back(&MO);
          if (MO.getReg() != From ||
              (!MI.isDebugInstr() &&
               (!MO.isRenamable() || MO.isImplicit() || MO.getSubReg() ||
                MI.isInlineAsm() ||
                (MI.isPseudo() && !isCostedPseudo(MI, *TRI)))))
            S.Legal = false;
        }
        if (Active && !MI.isDebugInstr())
          for (const MachineOperand &MO : MI.operands())
            if (MO.isRegMask() && MO.clobbersPhysReg(From))
              Segments[*Active].Legal = false;
      }
      if (any_of(B.successors(), [&](MachineBasicBlock *S) {
            return IsLiveIn(*S, From);
          })) {
        if (!Active) {
          unsigned N = Start(B.end(), false);
          Segments[N].Legal = false;
        }
        Segment &S = Segments[*Active];
        S.End = B.end();
        Exit[&B] = *Active;
      }
    }
    auto Root = [&](unsigned N) {
      while (Segments[N].Parent != N) {
        Segments[N].Parent = Segments[Segments[N].Parent].Parent;
        N = Segments[N].Parent;
      }
      return N;
    };
    for (auto [B, N] : Entry)
      for (MachineBasicBlock *Pred : B->predecessors()) {
        auto I = Exit.find(Pred);
        if (I == Exit.end())
          Segments[N].Legal = false;
        else
          Segments[Root(N)].Parent = Root(I->second);
      }

    // Each block is scanned backwards once. A destination may be used before
    // this segment or after it, provided it is dead throughout this segment.
    for (MachineBasicBlock &B : MF) {
      LiveRegUnits Live(*TRI);
      Live.addLiveOuts(B);
      auto Cursor = B.end();
      for (unsigned N : reverse(InBlock[&B])) {
        Segment &S = Segments[N];
        while (Cursor != S.End) {
          MachineInstr &MI = *--Cursor;
          if (!MI.isDebugInstr())
            Live.stepBackward(MI);
        }
        LiveRegUnits Unavailable = Live;
        while (Cursor != S.Begin) {
          MachineInstr &MI = *--Cursor;
          if (!MI.isDebugInstr()) {
            Unavailable.accumulate(MI);
            Live.stepBackward(MI);
          }
        }
        Unavailable.addUnits(Live.getBitVector());
        for (unsigned R = 0; R != 8; ++R)
          if (!Unavailable.available(PI32V2::R0 + R))
            S.Available &= ~(1u << R);
      }
    }
    SmallVector<SmallVector<unsigned, 4>, 32> Groups(Segments.size());
    for (unsigned N = 0; N != Segments.size(); ++N)
      Groups[Root(N)].push_back(N);
    for (auto &Group : Groups) {
      bool Legal = true;
      unsigned Available = 255, OldSize = 0;
      SmallPtrSet<MachineInstr *, 32> Instructions;
      for (unsigned N : Group) {
        const Segment &S = Segments[N];
        Legal &= S.Legal;
        Available &= S.Available;
        for (MachineOperand *MO : S.Operands)
          if (Instructions.insert(MO->getParent()).second)
            OldSize += encodedSize(*MO->getParent());
      }
      if (!Legal || !Available || Instructions.empty())
        continue;
      Register Best;
      unsigned BestSize = OldSize;
      for (unsigned R = 0; R != 8; ++R) {
        Register To = PI32V2::R0 + R;
        if (!(Available & (1u << R)) || MF.getRegInfo().isReserved(To) ||
            !mayWrite(To))
          continue;
        if ((R >= 4 || MF.getFunction().hasFnAttribute("interrupt")) &&
            none_of(MF.getFrameInfo().getCalleeSavedInfo(),
                    [&](const CalleeSavedInfo &CSI) {
                      return TRI->regsOverlap(CSI.getReg(), To);
                    }))
          continue;
        bool Fits = true;
        unsigned Size = 0;
        for (MachineInstr *MI : Instructions) {
          for (const MachineOperand &MO : MI->explicit_operands()) {
            if (!MO.isReg() || MO.getReg() != From || MI->isDebugInstr())
              continue;
            const TargetRegisterClass *RC =
                TII->getRegClass(MI->getDesc(), MO.getOperandNo());
            if (RC && !RC->contains(To))
              Fits = false;
          }
          Size += encodedSize(*MI, From, To);
        }
        if (Fits && Size < BestSize) {
          Best = To;
          BestSize = Size;
        }
      }
      if (!Best)
        continue;
      for (unsigned N : Group) {
        Segment &S = Segments[N];
        for (MachineOperand *MO : S.Operands) {
          bool Renamable = MO->isRenamable();
          MO->setReg(Best);
          MO->setIsRenamable(Renamable);
        }
        if (S.Incoming) {
          std::vector<MachineBasicBlock::RegisterMaskPair> OldLiveIns;
          S.Block->clearLiveIns(OldLiveIns);
          for (auto LI : OldLiveIns)
            S.Block->addLiveIn(Register(LI.PhysReg) == From
                                  ? Best : Register(LI.PhysReg), LI.LaneMask);
          S.Block->sortUniqueLiveIns();
        }
      }
      Changed = true;
    }
  }
  return Changed;
}

bool PI32V2SizeReduce::runOnMachineFunction(MachineFunction &MF) {
  if (!EnableSizeReduce || skipFunction(MF.getFunction()))
    return false;
  TII = MF.getSubtarget<PI32V2Subtarget>().getInstrInfo();
  TRI = &TII->getRegisterInfo();
  OutlinedWrites.reset();
  if (MF.isOutlined()) {
    OutlinedWrites.emplace(*TRI);
    for (const MachineBasicBlock &MBB : MF)
      for (const MachineInstr &MI : MBB)
        for (const MachineOperand &MO : MI.operands())
          if (MO.isReg() && MO.isDef() && MO.getReg())
            OutlinedWrites->addReg(MO.getReg());
  }
  if (RunStage != Local && EnablePseudoCosting &&
      !MF.getFrameInfo().isMaxCallFrameSizeComputed())
    MF.getFrameInfo().computeMaxCallFrameSize(MF);
  bool Changed = RunStage != Local && EnableGlobalRecolor &&
                 recolorCalleeSaved(MF);
  // Local renaming changes the availability of scratch registers. Run it
  // after sinking/tail duplication: otherwise a copy previously shared by
  // two loop paths can be duplicated into both successors by a later pass.
  if (RunStage == Global)
    return Changed;
  if (EnableCrossBlockRecolor) {
    Changed |= recolorRegions(MF);
    if (EnableFineRecolor)
      Changed |= recolorSegments(MF);
  }
  for (MachineBasicBlock &MBB : MF) {
    LiveRegUnits LiveOut(*TRI);
    LiveOut.addLiveOuts(MBB);
    LiveRegUnits Live = LiveOut;
    for (MachineInstr &MI : llvm::reverse(MBB)) {
      if (MI.isDebugInstr())
        continue;
      SmallVector<Register, 2> Defs;
      for (const MachineOperand &MO : MI.explicit_operands())
        if (MO.isReg() && MO.isDef() && MO.isRenamable() &&
            (EnableDyingSourceRecolor
                 ? PI32V2::GPRRegClass.contains(MO.getReg())
                 : PI32V2::GPRHiRegClass.contains(MO.getReg())) &&
            !is_contained(Defs, MO.getReg()))
          Defs.push_back(MO.getReg());
      for (Register R : Defs)
        if (Register To = recolor(MI, R, Live, LiveOut)) {
          if (!Live.available(R)) {
            Live.removeReg(R);
            Live.addReg(To);
          }
          Changed = true;
        }
      Live.stepBackward(MI);
    }
    if (EnableCopyRecolor)
      for (MachineInstr &MI : make_early_inc_range(MBB))
        if (isScalarMove(MI) && !MI.getOperand(1).isUndef() &&
            MI.getOperand(0).getReg() == MI.getOperand(1).getReg()) {
          MI.eraseFromParent();
          Changed = true;
        }

    // Fold adjacent aligned register-pair zeroings into 2-byte `r(2k+1)_r(2k) = 0`
    // and adjacent aligned register-pair moves into 2-byte `mov.pair`.
    auto pairFor = [&](Register Lo, Register Hi) -> MCRegister {
      MCRegister P = TRI->getMatchingSuperReg(Lo, PI32V2::sub_lo,
                                              &PI32V2::GPRPairRegClass);
      return P && TRI->getSubReg(P, PI32V2::sub_hi) == Hi.asMCReg()
                 ? P
                 : MCRegister();
    };
    auto isZeroLoad = [](const MachineInstr &MI) {
      return MI.getOpcode() == PI32V2::LI_S16 &&
             MI.getNumOperands() == 2 && MI.getOperand(0).isReg() &&
             PI32V2::GPRRegClass.contains(MI.getOperand(0).getReg()) &&
             !MI.getOperand(0).isDead() && MI.getOperand(1).isImm() &&
             MI.getOperand(1).getImm() == 0;
    };
    auto isPlainCopy = [](const MachineInstr &MI) {
      return isScalarMove(MI) && !MI.getOperand(0).isDead() &&
             !MI.getOperand(1).isUndef();
    };
    for (auto It = MBB.begin(), End = MBB.end(); It != End;) {
      MachineInstr &A = *It;
      if (A.isDebugOrPseudoInstr() && !A.isCopy()) {
        ++It;
        continue;
      }
      auto Next = std::next(It);
      while (Next != End && Next->isDebugInstr())
        ++Next;
      if (Next == End)
        break;
      MachineInstr &B = *Next;
      if (isZeroLoad(A) && isZeroLoad(B)) {
        Register D1 = A.getOperand(0).getReg(), D2 = B.getOperand(0).getReg();
        MCRegister P = pairFor(D1, D2);
        if (!P)
          P = pairFor(D2, D1);
        if (P) {
          TII->endDebugValues(It, Next, D2);
          BuildMI(MBB, A, A.getDebugLoc(), TII->get(PI32V2::LI_ZERO_PAIR), P);
          It = std::next(Next);
          A.eraseFromParent();
          B.eraseFromParent();
          Changed = true;
          continue;
        }
      } else if (isPlainCopy(A) && isPlainCopy(B)) {
        Register D1 = A.getOperand(0).getReg(), S1 = A.getOperand(1).getReg();
        Register D2 = B.getOperand(0).getReg(), S2 = B.getOperand(1).getReg();
        if (D1 != S2 && D1 != D2) {
          MCRegister DstP = pairFor(D1, D2), SrcP = pairFor(S1, S2);
          if (!DstP || !SrcP) {
            DstP = pairFor(D2, D1);
            SrcP = pairFor(S2, S1);
          }
          if (DstP && SrcP && DstP != SrcP) {
            bool Kill = A.getOperand(1).isKill() && B.getOperand(1).isKill();
            TII->endDebugValues(It, Next, D2);
            BuildMI(MBB, A, A.getDebugLoc(), TII->get(PI32V2::MOV_PAIR), DstP)
                .addReg(SrcP, getKillRegState(Kill));
            It = std::next(Next);
            A.eraseFromParent();
            B.eraseFromParent();
            Changed = true;
            continue;
          }
        }
      }
      ++It;
    }
  }
  return Changed;
}
