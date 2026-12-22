//===-- PI32V2FrameInfo.cpp - call-frame information ----------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Where the caller's registers are at each instruction (.debug_frame,
// .eh_frame), for a debugger's call stack. The last pass: it reads the final
// code, so that asking for debug information cannot change that code, and so
// that epilogues in if blocks and in outlined functions are described too.
//
// The CFA is sp at the function's entry (or r7 plus a constant, where r7 is the
// frame base), rets the return address; a push stores rets highest, then the
// registers downwards (pi32v2-isa docs/ABI.md section 6.2). A directive is
// added wherever an instruction's state is not the one described so far.
//
// An interrupt handler is the outermost frame: it returns through reti, and the
// code it interrupted may have been on another stack.
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/PI32V2MCTargetDesc.h"
#include "PI32V2.h"
#include "PI32V2InstrInfo.h"
#include "PI32V2Subtarget.h"
#include "llvm/ADT/PostOrderIterator.h"
#include "llvm/ADT/bit.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineModuleInfo.h"
#include "llvm/MC/MCDwarf.h"
#include <array>

using namespace llvm;

#define DEBUG_TYPE "pi32v2-frame-info"

namespace {
struct FrameState {
  static constexpr int NotSaved = 1;
  static constexpr unsigned Rets = 16;
  bool FromR7 = false; // the CFA is r7 + Offset, not sp + Offset
  int Offset = 0;
  std::array<int, 17> Saved; // r0-r15, rets: at CFA + this
  FrameState() { Saved.fill(NotSaved); }
  bool operator==(const FrameState &O) const {
    return FromR7 == O.FromR7 && Offset == O.Offset && Saved == O.Saved;
  }
};

// What an instruction does to the frame.
struct FrameOp {
  enum { None, Push, Pop, AddSP, ToR7, FromR7 } Kind = None;
  unsigned Mask = 0; // the registers pushed or popped, rets (or pc) bit 16
  int Bytes = 0;
};

class PI32V2FrameInfo : public MachineFunctionPass {
public:
  static char ID;
  PI32V2FrameInfo() : MachineFunctionPass(ID) {}
  bool runOnMachineFunction(MachineFunction &MF) override;
  StringRef getPassName() const override {
    return "PI32V2 call-frame information";
  }
  void getAnalysisUsage(AnalysisUsage &AU) const override {
    AU.addRequired<MachineModuleInfoWrapperPass>();
    AU.setPreservesAll();
    MachineFunctionPass::getAnalysisUsage(AU);
  }

private:
  bool Interrupt = false;
  // Of the outlined functions seen so far: the state on entry, and what a call
  // of one does to its caller's frame.
  DenseMap<const Function *, FrameState> Entries;
  DenseMap<const Function *, SmallVector<FrameOp, 2>> Effects;
  void step(const FrameOp &Op, FrameState &S) const;
  FrameState entryOfOutlined(const MachineFunction &MF) const;
  ArrayRef<FrameOp> effectOfCall(const MachineInstr &MI);
  void describe(MachineBasicBlock &MBB, MachineBasicBlock::iterator I,
                const FrameState &From, const FrameState &To) const;
};
} // namespace

char PI32V2FrameInfo::ID = 0;

INITIALIZE_PASS(PI32V2FrameInfo, DEBUG_TYPE, "PI32V2 call-frame information",
                false, false)

FunctionPass *llvm::createPI32V2FrameInfoPass() {
  return new PI32V2FrameInfo();
}

static FrameOp frameOp(const MachineInstr &MI) {
  auto Move = [&](auto Kind, unsigned Mask) {
    FrameOp Op;
    Op.Kind = Kind;
    Op.Mask = Mask;
    Op.Bytes = 4 * llvm::popcount(Mask);
    return Op;
  };
  constexpr unsigned Rets = 1u << FrameState::Rets;
  switch (MI.getOpcode()) {
  case PI32V2::PUSH_RETS_RMASK:
    return Move(FrameOp::Push, Rets | (MI.getOperand(0).getImm() & 0xFFFF));
  case PI32V2::PUSH_RMASK:
    return Move(FrameOp::Push, MI.getOperand(0).getImm() & 0xFFFF);
  case PI32V2::POP_RETS_RMASK:
  case PI32V2::POP_PC_RMASK:
    return Move(FrameOp::Pop, Rets | (MI.getOperand(0).getImm() & 0xFFFF));
  case PI32V2::POP_RMASK:
    return Move(FrameOp::Pop, MI.getOperand(0).getImm() & 0xFFFF);
  // the special registers of an interrupt handler: only the room they take
  case PI32V2::PUSH_SRL:
    return {FrameOp::AddSP, 0,
            -4 * llvm::popcount(unsigned(MI.getOperand(0).getImm()))};
  case PI32V2::POP_SRL:
    return {FrameOp::AddSP, 0,
            4 * llvm::popcount(unsigned(MI.getOperand(0).getImm()))};
  case PI32V2::ADD_SP_I_L:
    return {FrameOp::AddSP, 0, int(MI.getOperand(0).getImm())};
  case PI32V2::MOV_R_SR: // r7 = sp
    if (MI.getFlag(MachineInstr::FrameSetup))
      return {FrameOp::ToR7, 0, 0};
    break;
  case PI32V2::MOV_SR_R: // sp = r7
    if (MI.getFlag(MachineInstr::FrameDestroy))
      return {FrameOp::FromR7, 0, 0};
    break;
  default:
    break;
  }
  return {};
}

void PI32V2FrameInfo::step(const FrameOp &Op, FrameState &S) const {
  switch (Op.Kind) {
  case FrameOp::None:
    return;
  case FrameOp::ToR7:
  case FrameOp::FromR7:
    S.FromR7 = Op.Kind == FrameOp::ToR7;
    return;
  case FrameOp::AddSP:
    if (!S.FromR7)
      S.Offset -= Op.Bytes;
    return;
  case FrameOp::Push:
  case FrameOp::Pop:
    break;
  }
  if (S.FromR7)
    return;
  // (a variadic function's push of its argument registers saves nothing; where
  // a handler returns to is not in rets)
  unsigned Saves = Op.Mask & (Interrupt ? 0xFFFFu : ~0xFu);
  bool Push = Op.Kind == FrameOp::Push;
  if (Push)
    S.Offset += Op.Bytes;
  int At = -S.Offset;
  for (unsigned R = 0; R < S.Saved.size(); ++R) {
    if (!(Op.Mask >> R & 1))
      continue;
    if (Saves >> R & 1)
      S.Saved[R] = Push ? At : FrameState::NotSaved;
    At += 4;
  }
  if (!Push)
    S.Offset -= Op.Bytes;
}

static const Function *callee(const MachineInstr &MI, unsigned Opc) {
  if (MI.getOpcode() != Opc || !MI.getOperand(0).isGlobal())
    return nullptr;
  return dyn_cast<Function>(MI.getOperand(0).getGlobal());
}

// The machine outliner can move part of a prologue or epilogue into a function:
// calling it moves sp, or makes r7 the frame base.
ArrayRef<FrameOp> PI32V2FrameInfo::effectOfCall(const MachineInstr &MI) {
  const Function *F = callee(MI, PI32V2::PseudoCALL);
  if (!F)
    return {};
  auto It = Effects.find(F);
  if (It != Effects.end())
    return It->second;
  const MachineFunction *MF =
      getAnalysis<MachineModuleInfoWrapperPass>().getMMI().getMachineFunction(
          *F);
  if (!MF || !MF->isOutlined())
    return {};
  SmallVector<FrameOp, 2> Ops;
  for (const MachineInstr &I : MF->front()) {
    FrameOp Op = frameOp(I);
    if (Op.Kind == FrameOp::Push && Op.Mask >> FrameState::Rets) {
      Ops.clear(); // a frame of its own: balanced
      break;
    }
    if (Op.Kind != FrameOp::None)
      Ops.push_back(Op);
    append_range(Ops, SmallVector<FrameOp, 2>(effectOfCall(I)));
  }
  return Effects[F] = Ops;
}

// The state on entry to an outlined function, which can hold the end of its
// callers' epilogues: it follows from what the function releases, as sp is the
// CFA at the return.
FrameState PI32V2FrameInfo::entryOfOutlined(const MachineFunction &MF) const {
  FrameState S;
  int Pos = 0; // sp, from its value on entry (or from r7)
  SmallVector<std::pair<unsigned, int>, 16> Pops;
  for (const MachineInstr &MI : MF.front()) {
    FrameOp Op = frameOp(MI);
    switch (Op.Kind) {
    case FrameOp::None:
    case FrameOp::ToR7:
      break;
    case FrameOp::Push:
      Pos -= Op.Bytes;
      break;
    case FrameOp::Pop:
      for (unsigned R = 0, At = Pos; R < S.Saved.size(); ++R)
        if (Op.Mask >> R & 1) {
          if (R > 3 && Pos >= 0) // (below: its own push)
            Pops.push_back({R, At});
          At += 4;
        }
      Pos += Op.Bytes;
      break;
    case FrameOp::AddSP:
      Pos += Op.Bytes;
      break;
    case FrameOp::FromR7:
      S.FromR7 = true;
      Pos = 0;
      break;
    }
    auto It = Entries.find(callee(MI, PI32V2::PseudoTAIL));
    if (It != Entries.end()) {
      Pos += It->second.Offset;
      S.Saved = It->second.Saved;
    }
  }
  S.Offset = Pos;
  for (auto [R, At] : Pops)
    S.Saved[R] = At - Pos;
  return S;
}

// Directives that make the state To where it was From.
void PI32V2FrameInfo::describe(MachineBasicBlock &MBB,
                               MachineBasicBlock::iterator I,
                               const FrameState &From,
                               const FrameState &To) const {
  MachineFunction &MF = *MBB.getParent();
  const TargetSubtargetInfo &STI = MF.getSubtarget();
  auto Num = [&](MCRegister R) {
    return unsigned(STI.getRegisterInfo()->getDwarfRegNum(R, /*isEH=*/true));
  };
  auto Add = [&](const MCCFIInstruction &C) {
    BuildMI(MBB, I, DebugLoc(),
            STI.getInstrInfo()->get(TargetOpcode::CFI_INSTRUCTION))
        .addCFIIndex(MF.addFrameInst(C));
  };
  unsigned Base = Num(To.FromR7 ? PI32V2::R7 : PI32V2::SP);
  if (From.FromR7 != To.FromR7 && From.Offset != To.Offset)
    Add(MCCFIInstruction::cfiDefCfa(nullptr, Base, To.Offset));
  else if (From.FromR7 != To.FromR7)
    Add(MCCFIInstruction::createDefCfaRegister(nullptr, Base));
  else if (From.Offset != To.Offset)
    Add(MCCFIInstruction::cfiDefCfaOffset(nullptr, To.Offset));
  for (unsigned R = To.Saved.size(); R-- > 0;) {
    if (From.Saved[R] == To.Saved[R])
      continue;
    unsigned N = Num(R == FrameState::Rets ? MCRegister(PI32V2::RETS)
                                           : MCRegister(PI32V2::R0 + R));
    Add(To.Saved[R] == FrameState::NotSaved
            ? MCCFIInstruction::createRestore(nullptr, N)
            : MCCFIInstruction::createOffset(nullptr, N, To.Saved[R]));
  }
}

bool PI32V2FrameInfo::runOnMachineFunction(MachineFunction &MF) {
  const Function &F = MF.getFunction();
  if (!MF.needsFrameMoves() || F.hasFnAttribute(Attribute::Naked))
    return false;
  Interrupt = F.hasFnAttribute("interrupt");
  FrameState Entry;
  if (MF.isOutlined())
    Entries[&F] = Entry = entryOfOutlined(MF);

  // The state on entry to each block. A block nothing leads to (a landing pad,
  // an asm goto's target) has the frame of the function's body: that of the end
  // of the first block, or of what is known when it comes.
  DenseMap<const MachineBasicBlock *, FrameState> In;
  In[&MF.front()] = Entry;
  // Fn(MI, State) before each instruction; the state after the block.
  auto Walk = [&](MachineBasicBlock &MBB, FrameState S, auto Fn) {
    FrameState Outside;
    unsigned InIf = 0;
    for (MachineInstr &MI : make_early_inc_range(MBB)) {
      if (MI.isDebugInstr() || MI.isCFIInstruction())
        continue;
      FrameState Before = S;
      step(frameOp(MI), S);
      // During a call of an outlined piece, its return is what counts: the
      // caller's frame as it is then, sp the CFA the piece has.
      ArrayRef<FrameOp> Ops = effectOfCall(MI);
      for (const FrameOp &Op : Ops) {
        step(Op, S);
        if (Op.Kind != FrameOp::ToR7)
          step(Op, Before);
      }
      Fn(MI, Before);
      // An if block changes the frame only to return.
      if (InIf && --InIf == 0)
        S = Outside;
      if (PI32V2::isIfOpener(MI.getOpcode())) {
        Outside = S;
        InIf = MI.getOperand(2).getImm() + MI.getOperand(3).getImm();
      }
    }
    return S;
  };
  auto Nothing = [](MachineInstr &, const FrameState &) {};
  ReversePostOrderTraversal<MachineFunction *> RPO(&MF);
  FrameState Body = Entry;
  for (MachineBasicBlock *MBB : RPO) {
    FrameState Out = Walk(*MBB, In.lookup(MBB), Nothing);
    if (MBB == &MF.front())
      Body = Out;
    for (MachineBasicBlock *Succ : MBB->successors())
      In.try_emplace(Succ, Out);
  }

  // In the order of the code.
  FrameState Said;
  for (MachineBasicBlock &MBB : MF) {
    if (MBB.isBeginSection())
      Said = FrameState();
    auto It = In.find(&MBB);
    Walk(MBB, It == In.end() ? Body : It->second,
         [&](MachineInstr &MI, const FrameState &S) {
           if (!(S == Said))
             describe(MBB, MI, Said, S);
           Said = S;
         });
  }
  if (Interrupt) {
    MachineBasicBlock &MBB = MF.front();
    unsigned Rets = MF.getSubtarget().getRegisterInfo()->getDwarfRegNum(
        PI32V2::RETS, /*isEH=*/true);
    BuildMI(
        MBB, MBB.begin(), DebugLoc(),
        MF.getSubtarget().getInstrInfo()->get(TargetOpcode::CFI_INSTRUCTION))
        .addCFIIndex(
            MF.addFrameInst(MCCFIInstruction::createUndefined(nullptr, Rets)));
  }
  return true;
}
