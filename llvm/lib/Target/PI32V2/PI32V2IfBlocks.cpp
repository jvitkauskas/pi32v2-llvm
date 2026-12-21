//===-- PI32V2IfBlocks.cpp - PI32V2 if (...) { } blocks -------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// An `if (cond) {` instruction runs the following 1..4 instructions only when
// its condition holds, and an optional else part of 0..3 instructions when it
// does not (pi32v2-isa docs/COMPILER.md, confirmed on the FM-1). JieLi's
// compiler uses them for short conditional code; this pass, the last before
// emission, does the same with the final layout:
//
//   B: if (c) goto T        B: if (!c) {
//   F: 1..4 instructions        F's instructions (the last may be a goto,
//   T: ...                      a call, a return)
//                             }
//                           T: ...
//
//   B: if (c) goto T        B: if (!c) {
//   F: 1..4 instructions        F's instructions
//      goto J               } else {
//   T: 1..3 instructions        T's instructions
//   J: ...                  }
//                           J: ...
//
// when F (and T) have no other predecessor. Every instruction in a part must
// be one machine instruction when emitted (the counts are in the opener).
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/PI32V2MCTargetDesc.h"
#include "PI32V2.h"
#include "PI32V2InstrInfo.h"
#include "PI32V2Subtarget.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/Support/Debug.h"

using namespace llvm;

#define DEBUG_TYPE "pi32v2-if-blocks"

namespace {
class PI32V2IfBlocks : public MachineFunctionPass {
public:
  static char ID;
  PI32V2IfBlocks() : MachineFunctionPass(ID) {}
  bool runOnMachineFunction(MachineFunction &MF) override;
  StringRef getPassName() const override { return "PI32V2 if blocks"; }
  MachineFunctionProperties getRequiredProperties() const override {
    return MachineFunctionProperties().setNoVRegs();
  }

private:
  const PI32V2InstrInfo *TII = nullptr;
  bool convert(MachineBasicBlock &B);
  bool mergeSelects(MachineBasicBlock &B);
};
} // namespace

char PI32V2IfBlocks::ID = 0;

INITIALIZE_PASS(PI32V2IfBlocks, DEBUG_TYPE, "PI32V2 if blocks", false, false)

FunctionPass *llvm::createPI32V2IfBlocksPass() { return new PI32V2IfBlocks(); }

// The block opener for a compare-and-branch: the same condition, the same
// operands.
unsigned PI32V2::openerForBranch(unsigned Br) {
  switch (Br) {
  case PI32V2::BEQ_RR: case PI32V2::BEQ_RR_L: return PI32V2::IF_EQ_RR;
  case PI32V2::BNE_RR: case PI32V2::BNE_RR_L: return PI32V2::IF_NE_RR;
  case PI32V2::BGE_RR: case PI32V2::BGE_RR_L: return PI32V2::IF_GE_RR;
  case PI32V2::BLT_RR: case PI32V2::BLT_RR_L: return PI32V2::IF_LT_RR;
  case PI32V2::BGT_RR: case PI32V2::BGT_RR_L: return PI32V2::IF_GT_RR;
  case PI32V2::BLE_RR: case PI32V2::BLE_RR_L: return PI32V2::IF_LE_RR;
  case PI32V2::BGES_RR: case PI32V2::BGES_RR_L: return PI32V2::IFS_GE_RR;
  case PI32V2::BLTS_RR: case PI32V2::BLTS_RR_L: return PI32V2::IFS_LT_RR;
  case PI32V2::BGTS_RR: case PI32V2::BGTS_RR_L: return PI32V2::IFS_GT_RR;
  case PI32V2::BLES_RR: case PI32V2::BLES_RR_L: return PI32V2::IFS_LE_RR;
  // the openers take 12-bit constants, the branches 10 or 12
  case PI32V2::BEQ_RI: case PI32V2::BEQ_RI_L: return PI32V2::IF_EQ_RI_S12;
  case PI32V2::BNE_RI: case PI32V2::BNE_RI_L: return PI32V2::IF_NE_RI_S12;
  case PI32V2::BGE_RI: case PI32V2::BGE_RI_L: return PI32V2::IF_GE_RI_S12;
  case PI32V2::BLT_RI: case PI32V2::BLT_RI_L: return PI32V2::IF_LT_RI_S12;
  case PI32V2::BGT_RI: case PI32V2::BGT_RI_L: return PI32V2::IF_GT_RI_S12;
  case PI32V2::BLE_RI: case PI32V2::BLE_RI_L: return PI32V2::IF_LE_RI_S12;
  case PI32V2::BGES_RI: case PI32V2::BGES_RI_L: return PI32V2::IFS_GE_RI_S12;
  case PI32V2::BLTS_RI: case PI32V2::BLTS_RI_L: return PI32V2::IFS_LT_RI_S12;
  case PI32V2::BGTS_RI: case PI32V2::BGTS_RI_L: return PI32V2::IFS_GT_RI_S12;
  case PI32V2::BLES_RI: case PI32V2::BLES_RI_L: return PI32V2::IFS_LE_RI_S12;
  case PI32V2::BFEQ_RR: case PI32V2::BFEQ_RR_L: return PI32V2::IFF_EQ_RR;
  case PI32V2::BFUNE_RR: case PI32V2::BFUNE_RR_L: return PI32V2::IFF_UNE_RR;
  case PI32V2::BFUGE_RR: case PI32V2::BFUGE_RR_L: return PI32V2::IFF_UGE_RR;
  case PI32V2::BFLT_RR: case PI32V2::BFLT_RR_L: return PI32V2::IFF_LT_RR;
  case PI32V2::BFUGT_RR: case PI32V2::BFUGT_RR_L: return PI32V2::IFF_UGT_RR;
  case PI32V2::BFLE_RR: case PI32V2::BFLE_RR_L: return PI32V2::IFF_LE_RR;
  case PI32V2::BFGE_RR: case PI32V2::BFGE_RR_L: return PI32V2::IFF_GE_RR;
  case PI32V2::BFULT_RR: case PI32V2::BFULT_RR_L: return PI32V2::IFF_ULT_RR;
  case PI32V2::BFGT_RR: case PI32V2::BFGT_RR_L: return PI32V2::IFF_GT_RR;
  case PI32V2::BFULE_RR: case PI32V2::BFULE_RR_L: return PI32V2::IFF_ULE_RR;
  // a bit (a single-bit mask is a modified immediate) or a mask
  case PI32V2::BEQ_AND_RI: case PI32V2::BEQ_AND_MODIMM_RI_L:
    return PI32V2::IF_EQ_AND_RM;
  case PI32V2::BNE_AND_RI: case PI32V2::BNE_AND_MODIMM_RI_L:
    return PI32V2::IF_NE_AND_RM;
  case PI32V2::BEQ_AND_RR: return PI32V2::IF_EQ_AND_RR;
  case PI32V2::BNE_AND_RR: return PI32V2::IF_NE_AND_RR;
  case PI32V2::BEQ_RI_L_MODIMM: return PI32V2::IF_EQ_RI_MODIMM;
  case PI32V2::BNE_RI_L_MODIMM: return PI32V2::IF_NE_RI_MODIMM;
  case PI32V2::BGE_RI_L_MODIMM: return PI32V2::IF_GE_RI_MODIMM;
  case PI32V2::BLT_RI_L_MODIMM: return PI32V2::IF_LT_RI_MODIMM;
  case PI32V2::BGT_RI_L_MODIMM: return PI32V2::IF_GT_RI_MODIMM;
  case PI32V2::BLE_RI_L_MODIMM: return PI32V2::IF_LE_RI_MODIMM;
  case PI32V2::BGES_RI_L_MODIMM: return PI32V2::IFS_GE_RI_MODIMM;
  case PI32V2::BLTS_RI_L_MODIMM: return PI32V2::IFS_LT_RI_MODIMM;
  case PI32V2::BGTS_RI_L_MODIMM: return PI32V2::IFS_GT_RI_MODIMM;
  case PI32V2::BLES_RI_L_MODIMM: return PI32V2::IFS_LE_RI_MODIMM;
  default: return 0;
  }
}

bool PI32V2::isIfOpener(unsigned Opc) {
  switch (Opc) {
  case PI32V2::IF_EQ_RR: case PI32V2::IF_NE_RR: case PI32V2::IF_GE_RR:
  case PI32V2::IF_LT_RR: case PI32V2::IF_GT_RR: case PI32V2::IF_LE_RR:
  case PI32V2::IFS_GE_RR: case PI32V2::IFS_LT_RR: case PI32V2::IFS_GT_RR:
  case PI32V2::IFS_LE_RR: case PI32V2::IF_EQ_RI_S12: case PI32V2::IF_NE_RI_S12:
  case PI32V2::IF_GE_RI_S12: case PI32V2::IF_LT_RI_S12:
  case PI32V2::IF_GT_RI_S12: case PI32V2::IF_LE_RI_S12:
  case PI32V2::IFS_GE_RI_S12: case PI32V2::IFS_LT_RI_S12:
  case PI32V2::IFS_GT_RI_S12: case PI32V2::IFS_LE_RI_S12:
  case PI32V2::IFF_EQ_RR: case PI32V2::IFF_UNE_RR: case PI32V2::IFF_UGE_RR:
  case PI32V2::IFF_LT_RR: case PI32V2::IFF_UGT_RR: case PI32V2::IFF_LE_RR:
  case PI32V2::IFF_GE_RR: case PI32V2::IFF_ULT_RR: case PI32V2::IFF_GT_RR:
  case PI32V2::IFF_ULE_RR: case PI32V2::IF_EQ_AND_RM: case PI32V2::IF_NE_AND_RM:
  case PI32V2::IF_EQ_AND_RR: case PI32V2::IF_NE_AND_RR:
  case PI32V2::IF_EQ_RI_MODIMM: case PI32V2::IF_NE_RI_MODIMM:
  case PI32V2::IF_GE_RI_MODIMM: case PI32V2::IF_LT_RI_MODIMM:
  case PI32V2::IF_GT_RI_MODIMM: case PI32V2::IF_LE_RI_MODIMM:
  case PI32V2::IFS_GE_RI_MODIMM: case PI32V2::IFS_LT_RI_MODIMM:
  case PI32V2::IFS_GT_RI_MODIMM: case PI32V2::IFS_LE_RI_MODIMM:
    return true;
  default:
    return false;
  }
}

// A select is an if block of its own when emitted.
bool PI32V2::isSelect(unsigned Opc) {
  return Opc == PI32V2::SELECT_AND || Opc == PI32V2::SELECT_ANDI ||
         Opc == PI32V2::SELECT_CC || Opc == PI32V2::SELECT_CC_RI ||
         Opc == PI32V2::SELECT_CC_RRI || Opc == PI32V2::SELECT_CC_RII;
}

unsigned PI32V2::openerForSelect(const MachineInstr &MI) {
  unsigned Opc = MI.getOpcode(), CC = MI.getOperand(5).getImm();
  if (Opc == PI32V2::SELECT_AND || Opc == PI32V2::SELECT_ANDI)
    return CC == ISD::SETEQ ? PI32V2::IF_EQ_AND_RM : PI32V2::IF_NE_AND_RM;
  unsigned Br = PI32V2::branchForCond(CC);
  if (Opc == PI32V2::SELECT_CC_RI || Opc == PI32V2::SELECT_CC_RII) {
    // 12 bits, unsigned for an unsigned compare, or a modified immediate
    int64_t V = MI.getOperand(2).getImm();
    bool Fits12 = ISD::isUnsignedIntSetCC(ISD::CondCode(CC)) ? isUInt<12>(V)
                                                             : isInt<12>(V);
    Br = Fits12 ? PI32V2::branchWithImm(Br) : PI32V2::branchWithModImm(Br);
  }
  return PI32V2::openerForBranch(Br);
}

// The instructions of a part: each emits exactly one instruction; only the
// last may leave (goto, return, tail call). NoExit: none may.
static bool partCount(MachineBasicBlock &MBB, bool AllowLastExit,
                      unsigned &N) {
  N = 0;
  MachineInstr *Last = nullptr;
  for (MachineInstr &MI : MBB) {
    if (MI.isDebugInstr())
      continue;
    if (MI.isMetaInstruction() || MI.isInlineAsm() || MI.isBundle() ||
        MI.isCFIInstruction() || MI.isConditionalBranch() ||
        MI.isIndirectBranch() || // a switch's table follows it
        PI32V2::isIfOpener(MI.getOpcode()) || PI32V2::isSelect(MI.getOpcode()) ||
        MI.getOpcode() == PI32V2::PseudoTRAP) // btbclr, then a goto
      return false;
    if (Last && Last->isTerminator())
      return false; // something after a terminator
    Last = &MI;
    ++N;
  }
  if (Last && Last->isTerminator() && !AllowLastExit)
    return false;
  return true;
}

static MachineInstr *lastReal(MachineBasicBlock &MBB) {
  for (auto I = MBB.rbegin(); I != MBB.rend(); ++I)
    if (!I->isDebugInstr())
      return &*I;
  return nullptr;
}

static bool isGoto(const MachineInstr &MI) {
  return MI.getOpcode() == PI32V2::GOTO_S || MI.getOpcode() == PI32V2::GOTO_L;
}

// A call returns to the instruction after it, which then runs whatever the
// condition was: after a call in a then part the else part would run too. A
// call is the last instruction of a block, as in JieLi's code (also on the
// FM-1: Felucca's panel set-up broke with an else part after one). True if a
// call in MBB is followed by another instruction (Skip ignored).
static bool callNotLast(const MachineBasicBlock &MBB,
                        const MachineInstr *Skip = nullptr) {
  bool Call = false;
  for (const MachineInstr &MI : MBB) {
    if (MI.isDebugInstr() || &MI == Skip)
      continue;
    if (Call)
      return true;
    Call = MI.isCall() && !MI.isTerminator();
  }
  return false;
}

static bool hasCall(const MachineBasicBlock &MBB) {
  for (const MachineInstr &MI : MBB)
    if (MI.isCall() && !MI.isTerminator())
      return true;
  return false;
}

static bool simplePred(MachineBasicBlock &X, MachineBasicBlock &B) {
  return X.pred_size() == 1 && *X.pred_begin() == &B && !X.hasAddressTaken() &&
         !X.isEHPad() && !X.isMachineBlockAddressTaken() &&
         X.getAlignment() <= Align(2);
}

bool PI32V2IfBlocks::convert(MachineBasicBlock &B) {
  MachineFunction &MF = *B.getParent();
  MachineBasicBlock::iterator BrI = B.getFirstTerminator();
  if (BrI == B.end() || std::next(BrI) != B.end())
    return false; // one terminator: the conditional branch
  MachineInstr &Br = *BrI;
  unsigned Inv = PI32V2InstrInfo::inverseBranch(Br.getOpcode());
  unsigned Opener = Inv ? PI32V2::openerForBranch(Inv) : 0;
  if (!Opener)
    return false;
  // `if (r == 0) goto` of r0..r7 is 2 bytes, an opener 4: JieLi's compiler
  // keeps the branch there (also when an else part would save a goto)
  if ((Br.getOpcode() == PI32V2::BEQ_RI || Br.getOpcode() == PI32V2::BNE_RI) &&
      Br.getOperand(1).getImm() == 0 &&
      PI32V2::GPRLoRegClass.contains(Br.getOperand(0).getReg()))
    return false;
  MachineBasicBlock *T = Br.getOperand(2).getMBB();
  auto FIt = std::next(B.getIterator());
  if (FIt == MF.end() || &*FIt == T)
    return false;
  MachineBasicBlock &F = *FIt;
  if (!simplePred(F, B)) {
    LLVM_DEBUG(dbgs() << "if blocks: " << printMBBReference(F)
                      << " has other predecessors\n");
    return false;
  }
  auto AfterF = std::next(F.getIterator());
  if (AfterF == MF.end() || &*AfterF != T) {
    LLVM_DEBUG(dbgs() << "if blocks: " << printMBBReference(F)
                      << " is not followed by the target\n");
    return false;
  }
  unsigned NF;
  if (!partCount(F, true, NF) || NF < 1) {
    LLVM_DEBUG(dbgs() << "if blocks: " << printMBBReference(F)
                      << " is no part\n");
    return false;
  }
  MachineInstr *FLast = lastReal(F);

  MachineBasicBlock *ElsePart = nullptr, *Join = nullptr;
  unsigned NT = 0;
  if (FLast->isTerminator() && isGoto(*FLast) && NF >= 2 && simplePred(*T, B)) {
    // the diamond: F jumps over T to J, T falls through to J
    MachineBasicBlock *J = FLast->getOperand(0).getMBB();
    auto AfterT = std::next(T->getIterator());
    if (AfterT != MF.end() && &*AfterT == J && T->succ_size() == 1 &&
        *T->succ_begin() == J && partCount(*T, false, NT) && NT >= 1 &&
        NT <= 3 && NF - 1 <= 4 && !hasCall(F) && !callNotLast(*T)) {
      ElsePart = T;
      Join = J;
    } else
      NT = 0; // (partCount set it) no else part
  }
  if (!ElsePart && (NF > 4 || callNotLast(F)))
    return false;
  if (!ElsePart && !FLast->isTerminator() &&
      !(F.succ_size() == 1 && *F.succ_begin() == T))
    return false; // F must fall through to T, or leave

  // the opener, with the counts
  DebugLoc DL = Br.getDebugLoc();
  unsigned Then = ElsePart ? NF - 1 : NF;
  assert(Then >= 1 && Then <= 4 && NT <= 3 && "the opener's counts");
  BuildMI(B, BrI, DL, TII->get(Opener))
      .add(Br.getOperand(0))
      .add(Br.getOperand(1))
      .addImm(Then)
      .addImm(NT);
  Br.eraseFromParent();
  if (ElsePart)
    FLast->eraseFromParent(); // the goto over the else part
  // (a register the then part kills, or writes without using, that the else
  // part reads: the parts run one or the other, the instructions in a row say
  // otherwise)
  if (ElsePart) {
    const TargetRegisterInfo &TRI = TII->getRegisterInfo();
    for (MachineInstr &E : *ElsePart)
      for (const MachineOperand &MO : E.operands())
        if (MO.isReg() && MO.getReg() && MO.readsReg())
          for (MachineInstr &Th : F) {
            Th.clearRegisterKills(MO.getReg(), &TRI);
            for (MachineOperand &Def : Th.all_defs())
              if (Def.isDead() && TRI.regsOverlap(Def.getReg(), MO.getReg()))
                Def.setIsDead(false);
          }
  }
  B.splice(B.end(), &F, F.begin(), F.end());
  if (ElsePart)
    B.splice(B.end(), ElsePart, ElsePart->begin(), ElsePart->end());

  // successors
  B.removeSuccessor(&F);
  if (ElsePart) {
    B.removeSuccessor(ElsePart);
    if (!B.isSuccessor(Join))
      B.addSuccessor(Join);
  } else {
    for (MachineBasicBlock *S : F.successors())
      if (!B.isSuccessor(S))
        B.addSuccessor(S);
  }
  for (MachineBasicBlock *X : {&F, ElsePart}) {
    if (!X)
      continue;
    while (!X->succ_empty())
      X->removeSuccessor(X->succ_begin());
    X->eraseFromParent();
  }
  return true;
}

// Neighbouring selects on one condition (the words of a 64-bit value, a pair of
// results) become one block: if (a cc b) { d1 = t1; d2 = t2 }.
bool PI32V2IfBlocks::mergeSelects(MachineBasicBlock &B) {
  const TargetRegisterInfo &TRI = TII->getRegisterInfo();
  bool Changed = false;
  for (auto I = B.begin(); I != B.end();) {
    MachineInstr &First = *I++;
    if (!PI32V2::isSelect(First.getOpcode()))
      continue;
    unsigned Opener = PI32V2::openerForSelect(First);
    const MachineOperand &L = First.getOperand(1), &R = First.getOperand(2);
    SmallVector<MachineInstr *, 4> Run = {&First};
    for (; I != B.end() && Run.size() < 4; ++I) {
      if (I->isDebugInstr())
        continue;
      // The condition is read once: it must not change on the way.
      Register D = Run.back()->getOperand(0).getReg();
      if (!PI32V2::isSelect(I->getOpcode()) ||
          PI32V2::openerForSelect(*I) != Opener ||
          !I->getOperand(1).isIdenticalTo(L) ||
          !I->getOperand(2).isIdenticalTo(R) ||
          TRI.regsOverlap(D, L.getReg()) ||
          (R.isReg() && TRI.regsOverlap(D, R.getReg())))
        break;
      Run.push_back(&*I);
    }
    // (one with both values in its register is no instruction)
    SmallVector<MachineInstr *, 4> Moves;
    for (MachineInstr *S : Run)
      if (S->getOperand(3).isImm() ||
          S->getOperand(3).getReg() != S->getOperand(0).getReg())
        Moves.push_back(S);
    if (Moves.size() < 2)
      continue;
    auto If = BuildMI(B, First, First.getDebugLoc(), TII->get(Opener))
                  .addReg(L.getReg());
    if (R.isReg())
      If.addReg(R.getReg());
    else
      If.addImm(R.getImm());
    If.addImm(Moves.size()).addImm(0);
    for (MachineInstr *S : Moves) {
      const MachineOperand &V = S->getOperand(3);
      TII->endDebugValues(First, S, S->getOperand(0).getReg());
      auto Set = BuildMI(B, First, S->getDebugLoc(),
                         TII->get(V.isImm() ? PI32V2::LI_S16 : PI32V2::MOV_RR),
                         S->getOperand(0).getReg());
      if (V.isImm())
        Set.addImm(V.getImm());
      else
        Set.addReg(V.getReg(), getUndefRegState(V.isUndef()));
    }
    for (MachineInstr *S : Run)
      S->eraseFromParent();
    Changed = true;
  }
  return Changed;
}

bool PI32V2IfBlocks::runOnMachineFunction(MachineFunction &MF) {
  if (skipFunction(MF.getFunction()))
    return false;
  TII = MF.getSubtarget<PI32V2Subtarget>().getInstrInfo();
  bool Changed = false;
  for (auto I = MF.begin(); I != MF.end(); ++I)
    while (convert(*I))
      Changed = true;
  for (MachineBasicBlock &B : MF)
    Changed |= mergeSelects(B);
  return Changed;
}
