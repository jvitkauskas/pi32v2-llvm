//===-- PI32V2AsmPrinter.cpp - PI32V2 assembly and object output ----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Machine instructions become MC instructions: the pseudos of calls and
// returns their real forms (a call starts as call.s; the assembler backend
// relaxes it), symbols and blocks expressions.
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/PI32V2BaseInfo.h"
#include "MCTargetDesc/PI32V2InstPrinter.h"
#include "MCTargetDesc/PI32V2MCTargetDesc.h"
#include "PI32V2.h"
#include "PI32V2TargetMachine.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringMap.h"
#include "PI32V2Subtarget.h"
#include "PI32V2InstrInfo.h"
#include "TargetInfo/PI32V2TargetInfo.h"
#include "llvm/CodeGen/AsmPrinter.h"
#include "llvm/CodeGen/ISDOpcodes.h"
#include "llvm/CodeGen/MachineInstr.h"
#include "llvm/CodeGen/MachineJumpTableInfo.h"
#include "llvm/IR/InlineAsm.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/MC/MCSymbol.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/TargetSubtargetInfo.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/ErrorHandling.h"

using namespace llvm;

#define DEBUG_TYPE "asm-printer"

static cl::opt<bool> RepLoops(
    "pi32v2-rep-loops", cl::Hidden,
    cl::desc("PI32V2: use rep for short fixed-trip loops (may delay interrupts)"));

static cl::opt<bool> NoCompress(
    "pi32v2-no-compress", cl::Hidden,
    cl::desc("PI32V2: keep the general forms instead of the shorter ones"));

static cl::opt<bool> EnableParallel(
    "pi32v2-parallel", cl::Hidden, cl::init(true),
    cl::desc("PI32V2: issue an instruction in parallel with the 16-bit load "
             "or store after it (the # forms)"));

namespace {
class PI32V2AsmPrinter : public AsmPrinter {
public:
  static char ID;
  PI32V2AsmPrinter(TargetMachine &TM, std::unique_ptr<MCStreamer> Streamer)
      : AsmPrinter(TM, std::move(Streamer), ID) {}

  StringRef getPassName() const override { return "PI32V2 Assembly Printer"; }
  void SetupMachineFunction(MachineFunction &MF) override;
  void emitInstruction(const MachineInstr *MI) override;
  bool PrintAsmOperand(const MachineInstr *MI, unsigned OpNo,
                       const char *ExtraCode, raw_ostream &OS) override;
  bool PrintAsmMemoryOperand(const MachineInstr *MI, unsigned OpNo,
                             const char *ExtraCode, raw_ostream &OS) override;

private:
  // The instructions still to come in the open if block's parts.
  unsigned IfThen = 0, IfElse = 0;
  struct Repeat {
    const MachineInstr *Init, *Begin, *End;
    unsigned Bytes, Count;
  };
  SmallVector<Repeat, 2> Repeats;
  void tryRepeat(MachineBasicBlock &Pre);
  void emitRepeat(unsigned Bytes, unsigned Count);
  void emitOne(const MachineInstr *MI);
  bool lowerPlain(const MachineInstr *MI, MCInst &Inst);
  unsigned parallelTwin(const MCInst &A, const MachineInstr *MI);
  void emitBRJT(const MachineInstr *MI);
  void emitJumpTableInfo() override {} // the tables are inline (emitBRJT)
  void emitSelect(const MachineInstr *MI);
  void closeIfBlock();
  MCOperand lowerSymbol(const MachineOperand &MO, MCSymbol *Sym) const;
  bool lowerOperand(const MachineOperand &MO, MCOperand &Out) const;
};
} // namespace

char PI32V2AsmPrinter::ID = 0;

INITIALIZE_PASS(PI32V2AsmPrinter, "pi32v2-asm-printer",
                "PI32V2 Assembly Printer", false, false)

MCOperand PI32V2AsmPrinter::lowerSymbol(const MachineOperand &MO,
                                        MCSymbol *Sym) const {
  MCContext &Ctx = OutContext;
  const MCExpr *E = MCSymbolRefExpr::create(Sym, Ctx);
  if (!MO.isJTI() && !MO.isMBB() && MO.getOffset())
    E = MCBinaryExpr::createAdd(
        E, MCConstantExpr::create(MO.getOffset(), Ctx), Ctx);
  return MCOperand::createExpr(E);
}

bool PI32V2AsmPrinter::lowerOperand(const MachineOperand &MO,
                                    MCOperand &Out) const {
  switch (MO.getType()) {
  case MachineOperand::MO_Register:
    if (MO.isImplicit())
      return false;
    Out = MCOperand::createReg(MO.getReg());
    return true;
  case MachineOperand::MO_Immediate:
    Out = MCOperand::createImm(MO.getImm());
    return true;
  case MachineOperand::MO_MachineBasicBlock:
    Out = lowerSymbol(MO, MO.getMBB()->getSymbol());
    return true;
  case MachineOperand::MO_GlobalAddress:
    Out = lowerSymbol(MO, getSymbol(MO.getGlobal()));
    return true;
  case MachineOperand::MO_ExternalSymbol:
    Out = lowerSymbol(MO, GetExternalSymbolSymbol(MO.getSymbolName()));
    return true;
  case MachineOperand::MO_BlockAddress:
    Out = lowerSymbol(MO, GetBlockAddressSymbol(MO.getBlockAddress()));
    return true;
  case MachineOperand::MO_JumpTableIndex:
    Out = lowerSymbol(MO, GetJTISymbol(MO.getIndex()));
    return true;
  case MachineOperand::MO_ConstantPoolIndex:
    Out = lowerSymbol(MO, GetCPISymbol(MO.getIndex()));
    return true;
  case MachineOperand::MO_RegisterMask:
    return false;
  default:
    report_fatal_error("PI32V2: unknown operand type");
  }
}

// An inline asm operand: a register by its name, a number, a symbol.
bool PI32V2AsmPrinter::PrintAsmOperand(const MachineInstr *MI, unsigned OpNo,
                                       const char *ExtraCode, raw_ostream &OS) {
  if (ExtraCode && ExtraCode[0])
    return AsmPrinter::PrintAsmOperand(MI, OpNo, ExtraCode, OS);
  const MachineOperand &MO = MI->getOperand(OpNo);
  switch (MO.getType()) {
  case MachineOperand::MO_Register:
    OS << PI32V2InstPrinter::getRegisterName(MO.getReg());
    return false;
  case MachineOperand::MO_Immediate:
    OS << MO.getImm();
    return false;
  case MachineOperand::MO_GlobalAddress:
    PrintSymbolOperand(MO, OS);
    return false;
  default:
    return true;
  }
}

// An inline asm memory operand: [rN+0], which every access width takes
// (`%0 = %1`, `%0 = b%1 (u)`). JieLi's compiler has no form to follow: it
// prints nothing for one.
bool PI32V2AsmPrinter::PrintAsmMemoryOperand(const MachineInstr *MI,
                                             unsigned OpNo,
                                             const char *ExtraCode,
                                             raw_ostream &OS) {
  if (ExtraCode && ExtraCode[0])
    return true;
  const MachineOperand &MO = MI->getOperand(OpNo);
  if (!MO.isReg())
    return true;
  OS << '[' << PI32V2InstPrinter::getRegisterName(MO.getReg()) << "+0]";
  return false;
}

// An if block's closing lines in assembly text (an object needs none: the
// opener holds the counts): after the then part "} else {" or "}", after the
// else part "}".
void PI32V2AsmPrinter::closeIfBlock() {
  if (!IfThen && !IfElse)
    return;
  bool Text = OutStreamer->hasRawTextSupport();
  if (IfThen) {
    if (--IfThen)
      return;
    if (Text)
      OutStreamer->emitRawText(IfElse ? "\t} else {" : "\t}");
    return;
  }
  if (--IfElse == 0 && Text)
    OutStreamer->emitRawText("\t}");
}

void PI32V2AsmPrinter::SetupMachineFunction(MachineFunction &Fn) {
  AsmPrinter::SetupMachineFunction(Fn);
  Repeats.clear();
  if (RepLoops && Fn.getRegInfo().tracksLiveness() &&
      !Fn.getFunction().hasFnAttribute("interrupt"))
    for (MachineBasicBlock &Pre : llvm::reverse(Fn))
      tryRepeat(Pre);
}

// Fold a fallthrough LI and a single-block DBNZ loop. REP encodes the final
// byte count, so measure here after post-increment lowering and compression.
// Parallel twins have the same size. Emit the header at the first instruction
// of the loop so any alignment padding precedes it and is never repeated.
void PI32V2AsmPrinter::tryRepeat(MachineBasicBlock &Pre) {
  if (Pre.isEndSection() || Pre.succ_size() != 1)
    return;
  auto Init = Pre.getLastNonDebugInstr(/*SkipPseudoOp=*/false);
  if (Init == Pre.end() || Init->getOpcode() != PI32V2::LI_S16 ||
      Init->isBundled() || Init->getFlag(MachineInstr::FrameSetup) ||
      Init->getFlag(MachineInstr::FrameDestroy) || !Init->getOperand(1).isImm())
    return;
  int64_t N = Init->getOperand(1).getImm();
  MachineBasicBlock *Body = Pre.getNextNode();
  if (N < 2 || N > 32 || !Body || !Pre.isSuccessor(Body) ||
      Body->hasAddressTaken() || Body->isMachineBlockAddressTaken() ||
      Body->isEHPad() || Body->isInlineAsmBrIndirectTarget() ||
      Body->isBeginSection() || Body->pred_size() != 2 ||
      Body->succ_size() != 2 || !Body->isSuccessor(Body))
    return;
  const MachineBasicBlock *Exit = Body->getNextNode();
  if (!Exit || !Body->isSuccessor(Exit))
    return;
  auto Br = Body->getLastNonDebugInstr(/*SkipPseudoOp=*/false);
  MCRegister R = Init->getOperand(0).getReg().asMCReg();
  if (Br == Body->end() || Br->getOpcode() != PI32V2::PseudoDBNZ ||
      Br->isBundled() || Br->getOperand(0).getReg() != R ||
      Br->getOperand(1).getReg() != R || Br->getOperand(2).getMBB() != Body)
    return;
  // REP leaves the old register value intact, whereas DBNZ exits with zero.
  const auto *TRI = MF->getSubtarget().getRegisterInfo();
  for (const auto &Live : Exit->liveins())
    if (TRI->regsOverlap(Live.PhysReg, R))
      return;
  unsigned Bytes = 0;
  const auto *TII = MF->getSubtarget().getInstrInfo();
  for (const MachineInstr &I : *Body) {
    if (&I == &*Br)
      break;
    if (I.isDebugInstr())
      continue;
    // Some arithmetic and writeback forms are conservatively marked as
    // having side effects. Allow those explicitly, still checking memory.
    unsigned Skip;
    bool Known = PI32V2InstrInfo::postIncForm(I.getOpcode(), Skip) ||
                 I.getOpcode() == PI32V2::MADD_F_RRR ||
                 I.getOpcode() == PI32V2::ADD_F_RRR ||
                 I.getOpcode() == PI32V2::MUL_F_RRR;
    if (I.isMetaInstruction() || I.isBundled() || I.isTerminator() ||
        I.isCall() || I.isInlineAsm() || I.isBranch() || I.isReturn() ||
        (!Known && I.hasUnmodeledSideEffects()) ||
        I.readsRegister(R, TRI) || I.modifiesRegister(R, TRI) ||
        PI32V2::isIfOpener(I.getOpcode()) ||
        I.getFlag(MachineInstr::FrameSetup) ||
        I.getFlag(MachineInstr::FrameDestroy))
      return;
    for (const auto &MO : I.operands())
      if (!MO.isReg() && !MO.isImm())
        return;
    // Without memory metadata we cannot rule out volatile or atomic accesses.
    if (I.mayLoadOrStore() && I.memoperands_empty())
      return;
    for (const auto *M : I.memoperands())
      if (M->isVolatile() || M->isAtomic())
        return;
    MCInst Inst;
    if (!lowerPlain(&I, Inst))
      return;
    unsigned Size = TII->get(Inst.getOpcode()).getSize();
    if ((Size != 2 && Size != 4) || Bytes + Size > 32)
      return;
    Bytes += Size;
  }
  if (!Bytes)
    return;
  // An if block can end in a conditional initializer. Check this before
  // changing debug locations. Each arm counts instructions, not bytes.
  unsigned After = 0;
  for (const MachineInstr &I : llvm::reverse(Pre)) {
    if (I.isDebugInstr())
      continue;
    if (PI32V2::isIfOpener(I.getOpcode())) {
      if (I.getOperand(2).getImm() + I.getOperand(3).getImm() >= After)
        return;
      break;
    }
    ++After;
  }
  auto Begin = Body->getFirstNonDebugInstr(/*SkipPseudoOp=*/false);
  Repeats.push_back({&*Init, &*Begin, &*Br, Bytes, unsigned(N)});

  // The hardware counter has no GPR location. Invalidate descriptions of
  // the eliminated register before the debug handlers collect locations.
  auto DropCounter = [&](MachineInstr &MI) {
    if (MI.isDebugValue() && MI.readsRegister(R, TRI))
      MI.setDebugValueUndef();
  };
  for (auto I = std::next(Init); I != Pre.end(); ++I)
    DropCounter(*I);
  for (MachineInstr &I : *Body)
    DropCounter(I);
}

void PI32V2AsmPrinter::emitRepeat(unsigned Bytes, unsigned Count) {
  if (OutStreamer->hasRawTextSupport()) {
    OutStreamer->emitRawText(Twine("\trep ") + Twine(Count) + " {");
    return;
  }
  MCInst Inst;
  Inst.setOpcode(PI32V2::REP_I);
  Inst.addOperand(MCOperand::createImm(Bytes));
  Inst.addOperand(MCOperand::createImm(Count));
  EmitToStreamer(*OutStreamer, Inst);
}

void PI32V2AsmPrinter::emitInstruction(const MachineInstr *MI) {
  unsigned Opc = MI->getOpcode();
  if (!Repeats.empty()) {
    const Repeat &Rep = Repeats.back();
    if (MI == Rep.Init) {
      assert(!IfThen && !IfElse && "conditional repeat initializer");
      return;
    }
    if (MI == Rep.Begin) {
      emitRepeat(Rep.Bytes, Rep.Count);
    } else if (MI == Rep.End) {
      if (OutStreamer->hasRawTextSupport())
        OutStreamer->emitRawText("\t}");
      Repeats.pop_back();
      return;
    }
  }
  if (Opc == PI32V2::SELECT_CC || Opc == PI32V2::SELECT_CC_RI ||
      Opc == PI32V2::SELECT_CC_RRI || Opc == PI32V2::SELECT_CC_RII ||
      Opc == PI32V2::SELECT_AND || Opc == PI32V2::SELECT_ANDI) {
    emitSelect(MI); // never inside another block
    return;
  }
  emitOne(MI);
  if (PI32V2::isIfOpener(MI->getOpcode())) {
    IfThen = MI->getOperand(2).getImm();
    IfElse = MI->getOperand(3).getImm();
    return;
  }
  closeIfBlock();
}

// dst = f; if (a cc b) { dst = t }: the destination is f's register.
void PI32V2AsmPrinter::emitSelect(const MachineInstr *MI) {
  unsigned Opc = MI->getOpcode();
  bool ImmB = Opc == PI32V2::SELECT_CC_RI || Opc == PI32V2::SELECT_CC_RII;
  bool ImmT = Opc == PI32V2::SELECT_CC_RRI || Opc == PI32V2::SELECT_CC_RII;
  // (a bit test: the mask as b, eq or ne)
  Register Dst = MI->getOperand(0).getReg();
  bool And = Opc == PI32V2::SELECT_AND || Opc == PI32V2::SELECT_ANDI;
  ImmT |= Opc == PI32V2::SELECT_ANDI;
  ImmB |= And;
  if (!ImmT && MI->getOperand(3).getReg() == Dst)
    return; // both values in one register
  unsigned Opener;
  if (And)
    Opener = MI->getOperand(5).getImm() == ISD::SETEQ ? PI32V2::IF_EQ_AND_RM
                                                      : PI32V2::IF_NE_AND_RM;
  else {
    unsigned CC = MI->getOperand(5).getImm();
    unsigned Br = PI32V2::branchForCond(CC);
    if (ImmB) {
      int64_t V = MI->getOperand(2).getImm();
      bool Fits12 = (CC == ISD::SETUGE || CC == ISD::SETULT ||
                     CC == ISD::SETUGT || CC == ISD::SETULE)
                        ? isUInt<12>(V)
                        : isInt<12>(V);
      Br = Fits12 ? PI32V2::branchWithImm(Br) : PI32V2::branchWithModImm(Br);
    }
    Opener = PI32V2::openerForBranch(Br);
  }
  MCInst Set;
  if (ImmT) {
    Set.setOpcode(PI32V2::LI_S16);
    Set.addOperand(MCOperand::createReg(Dst));
    Set.addOperand(MCOperand::createImm(MI->getOperand(3).getImm()));
  } else {
    Set.setOpcode(PI32V2::MOV_RR);
    Set.addOperand(MCOperand::createReg(Dst));
    Set.addOperand(MCOperand::createReg(MI->getOperand(3).getReg()));
  }
  if (!NoCompress)
    PI32V2::compressInst(Set, *MF->getSubtarget().getInstrInfo(),
                         *OutContext.getRegisterInfo());
  // A register of r0..r7 compared with zero skips the move by a 2-byte
  // branch (beqz, bnez); an opener takes 4 (as in JieLi's compiler).
  Register A = MI->getOperand(1).getReg();
  unsigned CC = And ? 0 : MI->getOperand(5).getImm();
  if (ImmB && !And && MI->getOperand(2).getImm() == 0 &&
      (CC == ISD::SETEQ || CC == ISD::SETNE) &&
      PI32V2::GPRLoRegClass.contains(A)) {
    MCSymbol *Skip = OutContext.createTempSymbol("sel");
    MCInst Br;
    Br.setOpcode(CC == ISD::SETEQ ? PI32V2::BNE_RI : PI32V2::BEQ_RI);
    Br.addOperand(MCOperand::createReg(A));
    Br.addOperand(MCOperand::createImm(0));
    Br.addOperand(
        MCOperand::createExpr(MCSymbolRefExpr::create(Skip, OutContext)));
    if (!NoCompress)
      PI32V2::compressInst(Br, *MF->getSubtarget().getInstrInfo(),
                           *OutContext.getRegisterInfo());
    EmitToStreamer(*OutStreamer, Br);
    EmitToStreamer(*OutStreamer, Set);
    OutStreamer->emitLabel(Skip);
    return;
  }
  MCInst If;
  If.setOpcode(Opener);
  If.addOperand(MCOperand::createReg(A));
  If.addOperand(ImmB ? MCOperand::createImm(MI->getOperand(2).getImm())
                     : MCOperand::createReg(MI->getOperand(2).getReg()));
  If.addOperand(MCOperand::createImm(1));
  If.addOperand(MCOperand::createImm(0));
  EmitToStreamer(*OutStreamer, If);
  IfThen = 1;
  IfElse = 0;
  EmitToStreamer(*OutStreamer, Set);
  closeIfBlock();
}

// Whether an inline asm may hold a directive: a dot that starts a word. One
// inside a word is an instruction's (r0.l, r6.b0, 1.5). A local label counts as
// a directive here, which only costs a larger table.
static bool mayHoldDirective(StringRef Asm) {
  for (size_t I = Asm.find('.'); I != StringRef::npos; I = Asm.find('.', I + 1))
    if ((I == 0 || (!isAlnum(Asm[I - 1]) && Asm[I - 1] != '_')) &&
        I + 1 < Asm.size() && isAlpha(Asm[I + 1]))
      return true;
  return false;
}

// A switch. The table follows the instruction, so the entries are the forward
// distances of the cases: tbb (bytes) or tbh (halfwords, the index doubled),
// target = the table's start + 2 * entry, as JieLi's compiler makes them. A
// case placed before the switch, or one too far for halfwords: the addresses
// themselves, loaded from an inline table.
void PI32V2AsmPrinter::emitBRJT(const MachineInstr *MI) {
  Register Idx = MI->getOperand(2).getReg(), Tmp = MI->getOperand(1).getReg();
  const std::vector<MachineBasicBlock *> &Cases =
      MF->getJumpTableInfo()->getJumpTables()[MI->getOperand(3).getIndex()].MBBs;
  const PI32V2InstrInfo &TII = *MF->getSubtarget<PI32V2Subtarget>().getInstrInfo();
  // the layout from here: the most bytes up to each block (a branch may grow)
  DenseMap<const MachineBasicBlock *, uint64_t> At;
  bool Seen = false;
  bool Unbounded = false; // past an inline asm whose size isn't known
  uint64_t Pos = 0;
  for (const MachineBasicBlock &B : *MF) {
    if (&B == MI->getParent()) {
      Seen = true;
      continue;
    }
    if (!Seen)
      continue;
    if (B.getAlignment() > Align(2))
      Pos += B.getAlignment().value() - 1;
    // getInstSizeInBytes bounds an inline asm's instructions, but not what its
    // directives (.p2align, .rept, .space with a fill) emit: the cases after
    // one of those get a table of addresses. Should a size still be wrong (an
    // asm macro), the assembler reports the entry that doesn't fit.
    if (!Unbounded)
      At[&B] = Pos;
    for (const MachineInstr &I : B) {
      if (I.isInlineAsm() &&
          mayHoldDirective(
              I.getOperand(InlineAsm::MIOp_AsmString).getSymbolName()))
        Unbounded = true;
      Pos += TII.getInstSizeInBytes(I);
    }
    Pos += 1; // alignment
  }
  uint64_t Far = 0;
  bool Forward = true;
  for (const MachineBasicBlock *C : Cases) {
    auto It = At.find(C);
    if (It == At.end()) {
      Forward = false;
      break;
    }
    Far = std::max(Far, It->second);
  }
  auto Emit = [&](unsigned Opc, std::initializer_list<MCOperand> Ops) {
    MCInst I;
    I.setOpcode(Opc);
    for (const MCOperand &O : Ops)
      I.addOperand(O);
    if (!NoCompress)
      PI32V2::compressInst(I, *MF->getSubtarget().getInstrInfo(),
                           *OutContext.getRegisterInfo());
    EmitToStreamer(*OutStreamer, I);
  };
  MCOperand R = MCOperand::createReg(Idx);
  uint64_t N = Cases.size();
  auto Entries = [&](unsigned Size) {
    MCSymbol *Start = OutContext.createTempSymbol("jts");
    OutStreamer->emitLabel(Start);
    for (const MachineBasicBlock *C : Cases)
      OutStreamer->emitValue(
          MCBinaryExpr::createDiv(
              MCBinaryExpr::createSub(MCSymbolRefExpr::create(C->getSymbol(), OutContext),
                                      MCSymbolRefExpr::create(Start, OutContext),
                                      OutContext),
              MCConstantExpr::create(2, OutContext), OutContext),
          Size);
    OutStreamer->emitValueToAlignment(Align(2));
  };
  if (Forward && N + 1 + Far <= 2 * 255) {
    Emit(PI32V2::TBB, {R});
    Entries(1);
    return;
  }
  if (Forward && 2 * N + 2 + Far <= 2 * 65535) {
    Emit(PI32V2::LSL_RRI_L, {R, R, MCOperand::createImm(1)});
    Emit(PI32V2::TBH, {R});
    Entries(2);
    return;
  }
  MCSymbol *Table = OutContext.createTempSymbol("jta");
  Emit(PI32V2::LI_U32, {MCOperand::createReg(Tmp),
                        MCOperand::createExpr(MCSymbolRefExpr::create(Table, OutContext))});
  Emit(PI32V2::LD_W_IDXS, {R, MCOperand::createReg(Tmp), R});
  Emit(PI32V2::GOTO_R, {R});
  OutStreamer->emitValueToAlignment(Align(4));
  OutStreamer->emitLabel(Table);
  for (const MachineBasicBlock *C : Cases)
    OutStreamer->emitValue(MCSymbolRefExpr::create(C->getSymbol(), OutContext), 4);
}

// An instruction that becomes one MC instruction of its own: a memory access
// with a written-back base (its form), or any instruction without a lowering of
// its own here (false for those).
bool PI32V2AsmPrinter::lowerPlain(const MachineInstr *MI, MCInst &Inst) {
  unsigned Opc = MI->getOpcode();
  unsigned Skip;
  if (unsigned Form = PI32V2InstrInfo::postIncForm(Opc, Skip)) {
    Inst.setOpcode(Form);
    for (unsigned K = 0; K < MI->getNumOperands(); ++K) {
      MCOperand Op;
      if (K != Skip && lowerOperand(MI->getOperand(K), Op))
        Inst.addOperand(Op);
    }
  } else {
    if (MI->isPseudo() || MI->isCall() || MI->isReturn() || MI->isInlineAsm())
      return false;
    Inst.setOpcode(Opc);
    for (const MachineOperand &MO : MI->operands()) {
      MCOperand Op;
      if (lowerOperand(MO, Op))
        Inst.addOperand(Op);
    }
  }
  if (!NoCompress)
    PI32V2::compressInst(Inst, *MF->getSubtarget().getInstrInfo(),
                         *OutContext.getRegisterInfo());
  return true;
}

// Parallel issue (MCTargetDesc/PI32V2Parallel.cpp): A's # twin when the next
// instruction of the block that takes bytes makes a packet with it, else 0.
// Never in an if block (which has no # forms), and not when minimizing size:
// the twins are the same size, but their other bit compresses worse (m-bootloader's
// packed stage 1: about 80 bytes more).
unsigned PI32V2AsmPrinter::parallelTwin(const MCInst &A,
                                        const MachineInstr *MI) {
  if (!EnableParallel || IfThen || IfElse || MF->getFunction().hasMinSize())
    return 0;
  const MCInstrInfo &MII = *MF->getSubtarget().getInstrInfo();
  if (!PI32V2::parallelTwin(A.getOpcode(), MII))
    return 0;
  const MachineInstr *Next = MI->getNextNode();
  while (Next && (Next->isDebugInstr() || Next->isKill() || Next->isImplicitDef()))
    Next = Next->getNextNode();
  MCInst B;
  if (!Next || Next->isBundled() || !lowerPlain(Next, B) ||
      !PI32V2::canIssueParallel(A, B, MII, *OutContext.getRegisterInfo()))
    return 0;
  return PI32V2::parallelTwin(A.getOpcode(), MII);
}

void PI32V2AsmPrinter::emitOne(const MachineInstr *MI) {
  MCInst Inst;
  switch (MI->getOpcode()) {
  case PI32V2::PseudoBRJT:
    emitBRJT(MI);
    return;
  case PI32V2::PseudoDBNZ: {
    MCOperand Target;
    lowerOperand(MI->getOperand(2), Target);
    Inst.setOpcode(PI32V2::DBNZ_R);
    Inst.addOperand(MCOperand::createReg(MI->getOperand(1).getReg()));
    Inst.addOperand(Target);
    EmitToStreamer(*OutStreamer, Inst);
    return;
  }
  case PI32V2::SELECT_AND:
  case PI32V2::SELECT_ANDI:
  case PI32V2::SELECT_CC:
  case PI32V2::SELECT_CC_RI:
  case PI32V2::SELECT_CC_RRI:
  case PI32V2::SELECT_CC_RII:
    emitSelect(MI);
    return;
  case PI32V2::PseudoTRAP: {
    // btbclr traps as an illegal instruction, but the exception is taken late on the AC791N: the goto to
    // itself is what keeps the code from running on until it arrives.
    Inst.setOpcode(PI32V2::BTBCLR);
    EmitToStreamer(*OutStreamer, Inst);
    MCInst Loop;
    // PI32V2IfBlocks never puts a trap in an if block, where a goto takes its 32-bit form.
    assert(!IfThen && !IfElse && "a trap in an if block");
    // The offset as an immediate (-2: to itself), not a label: no fixup, so the assembler never relaxes it
    // to the 32-bit form (as -mc-relax-all would), and the trap stays the four bytes getInstSizeInBytes says.
    Loop.setOpcode(PI32V2::GOTO_S);
    Loop.addOperand(MCOperand::createImm(-2));
    EmitToStreamer(*OutStreamer, Loop);
    return;
  }
  case PI32V2::PseudoRET:
    // an interrupt handler returns to reti
    Inst.setOpcode(MF->getFunction().hasFnAttribute("interrupt") ? PI32V2::RTI
                                                                  : PI32V2::RTS);
    EmitToStreamer(*OutStreamer, Inst);
    return;
  case PI32V2::PseudoCALL:
  case PI32V2::PseudoCALLR:
  case PI32V2::PseudoTAIL: {
    unsigned Opc = MI->getOpcode() == PI32V2::PseudoCALL    ? PI32V2::CALL_S
                   : MI->getOpcode() == PI32V2::PseudoCALLR ? PI32V2::CALL_R
                                                            : PI32V2::GOTO_S;
    Inst.setOpcode(Opc);
    for (const MachineOperand &MO : MI->operands()) {
      MCOperand Op;
      if (lowerOperand(MO, Op)) {
        Inst.addOperand(Op); // the target only; the rest are the argument registers
        break;
      }
    }
    if (!NoCompress)
      PI32V2::compressInst(Inst, *MF->getSubtarget().getInstrInfo(),
                           *OutContext.getRegisterInfo());
    if ((IfThen || IfElse) && Inst.getOpcode() == PI32V2::GOTO_S)
      Inst.setOpcode(PI32V2::GOTO_L);
    EmitToStreamer(*OutStreamer, Inst);
    return;
  }
  default:
    break;
  }
  if (!lowerPlain(MI, Inst)) {
    // a pseudo without a form of its own
    Inst = MCInst();
    Inst.setOpcode(MI->getOpcode());
    for (const MachineOperand &MO : MI->operands()) {
      MCOperand Op;
      if (lowerOperand(MO, Op))
        Inst.addOperand(Op);
    }
    if (!NoCompress)
      PI32V2::compressInst(Inst, *MF->getSubtarget().getInstrInfo(),
                           *OutContext.getRegisterInfo());
  }
  // In an if block a goto is the 32-bit form, as JieLi's compiler emits it
  // (it never puts the 16-bit one there, even for a near target).
  if ((IfThen || IfElse) && Inst.getOpcode() == PI32V2::GOTO_S)
    Inst.setOpcode(PI32V2::GOTO_L);
  if (unsigned Twin = parallelTwin(Inst, MI))
    Inst.setOpcode(Twin);
  EmitToStreamer(*OutStreamer, Inst);
}

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void
LLVMInitializePI32V2AsmPrinter() {
  RegisterAsmPrinter<PI32V2AsmPrinter> X(getThePI32V2Target());
}
