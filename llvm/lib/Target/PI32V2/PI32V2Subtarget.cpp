//===-- PI32V2Subtarget.cpp - PI32V2 subtarget ----------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "PI32V2Subtarget.h"
#include "MCTargetDesc/PI32V2MCTargetDesc.h"
#include "PI32V2SelectionDAGInfo.h"
#include "llvm/CodeGen/MachineScheduler.h"
#include "llvm/CodeGen/SelectionDAGISel.h"

#define DEBUG_TYPE "pi32v2-subtarget"

#define GET_SUBTARGETINFO_TARGET_DESC
#define GET_SUBTARGETINFO_CTOR
#include "PI32V2GenSubtargetInfo.inc"
#include "llvm/CodeGen/FunctionLoweringInfo.h"
#include "llvm/CodeGen/SelectionDAGISel.h"
#include "llvm/IR/BasicBlock.h"
#include "llvm/IR/Instructions.h"

using namespace llvm;

PI32V2Subtarget &
PI32V2Subtarget::initializeSubtargetDependencies(StringRef CPU, StringRef FS) {
  ParseSubtargetFeatures(CPU.empty() ? "generic" : CPU,
                         CPU.empty() ? "generic" : CPU, FS);
  return *this;
}

PI32V2Subtarget::PI32V2Subtarget(const Triple &TT, StringRef CPU, StringRef FS,
                                 const TargetMachine &TM)
    : PI32V2GenSubtargetInfo(TT, CPU, /*TuneCPU=*/CPU, FS),
      InstrInfo(initializeSubtargetDependencies(CPU, FS)), TLInfo(TM, *this),
      FrameLowering(*this) {
  TSInfo = std::make_unique<PI32V2SelectionDAGInfo>();
}

PI32V2Subtarget::~PI32V2Subtarget() = default;

// True for a block with much 64-bit arithmetic (ciphers, hashes): each value is
// two registers, and few are live before some spill.
static bool manyWide(const MachineBasicBlock *MBB) {
  const BasicBlock *BB = MBB ? MBB->getBasicBlock() : nullptr;
  return BB && count_if(*BB, [](const Instruction &I) {
                 return I.getType()->isIntegerTy(64);
               }) >= 10;
}

// The DAG in source order for speed: the ILP list scheduler (the default
// without a scheduling model) starts many values early, which a loop then
// keeps in registers or on the stack (Ripple's audio loops: 3 % more
// instructions). For size it measures a little smaller, so it stays there,
// except where 64-bit values fill the registers: the order for the least
// register pressure (SHAKE's permutation at -Os: 13 % smaller, and 21300
// cycles instead of 25800 on the FM-1). The ILP scheduler's time grows with the
// square of the block (a table built by a constructor: 25000 instructions, 20
// seconds), so a huge block is in source order for size too.
static ScheduleDAGSDNodes *createPI32V2DAGScheduler(SelectionDAGISel *IS,
                                                    CodeGenOptLevel OL) {
  if (OL != CodeGenOptLevel::None && IS->MF->getFunction().hasOptSize() &&
      IS->CurDAG->allnodes_size() < 10000)
    return manyWide(IS->FuncInfo->MBB) ? createBURRListDAGScheduler(IS, OL)
                                       : createILPListDAGScheduler(IS, OL);
  return createSourceListDAGScheduler(IS, OL);
}

RegisterScheduler::FunctionPassCtor
PI32V2Subtarget::getDAGScheduler(CodeGenOptLevel) const {
  return createPI32V2DAGScheduler;
}

// A region that ends at a call (the call, which moves sp, bounds it) sets up the
// arguments: scheduled top-down, a value stored to the stack is stored before
// r0..r3 are loaded; bottom-up kept it live across them, in a register that
// then had to be saved (a push and a pop in the function). Elsewhere both
// directions, which measured faster.
void PI32V2Subtarget::overrideSchedPolicy(MachineSchedPolicy &Policy,
                                          const SchedRegion &Region) const {
  MachineBasicBlock::iterator End = Region.RegionEnd;
  if (End != Region.RegionBegin->getParent()->end() && End->isCall())
    Policy.OnlyTopDown = true;
}

// Instructions whose result is ready one cycle after the next instruction would
// read it; other results, the floating-point ones among them, are ready at once
// (the cycles they take hold up every instruction after them, dependent or
// not).
static bool hasLateResult(const MachineInstr &MI) {
  switch (MI.getOpcode()) {
  case PI32V2::MUL_RR:
  case PI32V2::MUL_RRR:
  case PI32V2::MUL_MODIMM_RRI:
  case PI32V2::ABS_RR:
  case PI32V2::SMAX_RRR:
  case PI32V2::SMIN_RRR:
  case PI32V2::UMAX_RRR:
  case PI32V2::UMIN_RRR:
  case PI32V2::SAT16_S_RR:
    return true;
  default:
    return MI.mayLoad();
  }
}

// Whether MI's operand is (part of) the address it accesses.
static bool isAddress(const MachineInstr &MI, unsigned OpIdx) {
  if (!MI.mayLoadOrStore() || MI.isCall() || MI.isInlineAsm())
    return false;
  switch (MI.getOpcode()) {
  case PI32V2::STW_FI:
  case PI32V2::STB_FI:
  case PI32V2::STH_FI:
  case PI32V2::STP_FI:
    return false;
  }
  // a store's value is its last operand
  return !MI.mayStore() || OpIdx + 1 != MI.getNumExplicitOperands();
}

// How many cycles after Def the use can be issued without waiting, measured on
// an FM-1: an address is read two cycles earlier than any other operand, except
// that the base an access has just stepped is ready at once.
void PI32V2Subtarget::adjustSchedDependency(SUnit *Def, int DefOpIdx,
                                            SUnit *Use, int UseOpIdx, SDep &Dep,
                                            const TargetSchedModel *) const {
  if (Dep.getKind() != SDep::Data || !Def->isInstr() || !Use->isInstr() ||
      DefOpIdx < 0 || UseOpIdx < 0)
    return;
  const MachineInstr &D = *Def->getInstr(), &U = *Use->getInstr();
  if (unsigned(DefOpIdx) >= D.getNumExplicitOperands() ||
      unsigned(UseOpIdx) >= U.getNumExplicitOperands())
    return;
  unsigned Skip;
  if (PI32V2InstrInfo::postIncForm(D.getOpcode(), Skip) &&
      D.getOperand(DefOpIdx).isTied()) {
    Dep.setLatency(1);
    return;
  }
  Dep.setLatency(1 + hasLateResult(D) + 2 * isAddress(U, UseOpIdx));
}
