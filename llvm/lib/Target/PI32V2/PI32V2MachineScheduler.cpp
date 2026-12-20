//===-- PI32V2MachineScheduler.cpp - PI32V2 scheduling before allocation --===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The generic scheduler, with one preference added: an instruction with a #
// twin goes right before a short load or store it is independent of, so that
// the two are issued in parallel. PI32V2Packetize makes such pairs after
// register allocation, but there a register that is used again ties
// instructions down that had nothing to do with each other (in an audio
// filter's loop, the only results left to move all reused the register the
// sample is loaded into). Here the two are put together first, and the
// allocator then gives their results different registers.
//
// The order also follows how long a result takes to be ready, see
// PI32V2Subtarget::adjustSchedDependency.
//
//===----------------------------------------------------------------------===//

#include "PI32V2MachineScheduler.h"
#include "MCTargetDesc/PI32V2BaseInfo.h"
#include "MCTargetDesc/PI32V2MCTargetDesc.h"
#include "PI32V2InstrInfo.h"
#include "llvm/CodeGen/MachineInstr.h"
#include "llvm/Support/CommandLine.h"

using namespace llvm;

static cl::opt<bool> EnablePairSched(
    "pi32v2-enable-pair-sched", cl::Hidden, cl::init(true),
    cl::desc("PI32V2: schedule instructions next to the short loads and "
             "stores they can be issued in parallel with"));

// The first of a pair: an instruction with a # twin whose flags nobody reads.
static bool hasTwin(const SUnit &SU, const MCInstrInfo &MII) {
  const MachineInstr &MI = *SU.getInstr();
  if (MI.isPseudo() || MI.mayLoadOrStore() ||
      !PI32V2::parallelTwin(MI.getOpcode(), MII))
    return false;
  for (const MachineOperand &MO : MI.operands())
    if (MO.isReg() && MO.getReg() == PI32V2::PSR &&
        (MO.isUse() || !MO.isDead()))
      return false;
  // a counter's decrement becomes part of the branch that tests it
  // (PI32V2DecBranch.cpp)
  if (MI.getOpcode() == PI32V2::ADD_S14_RRI && MI.getOperand(2).isImm() &&
      MI.getOperand(2).getImm() == -1)
    for (const SDep &D : SU.Succs)
      if (D.getSUnit()->isBoundaryNode() && D.getKind() == SDep::Data)
        return false;
  return true;
}

void PI32V2SchedStrategy::initialize(ScheduleDAGMI *Dag) {
  GenericScheduler::initialize(Dag);
  Kinds.clear();
  TopLast = BotLast = nullptr;
  if (!EnablePairSched)
    return;
  for (const SUnit &SU : Dag->SUnits)
    Kinds.push_back(PI32V2InstrInfo::isShortMemory(*SU.getInstr()) ? Second
                    : hasTwin(SU, *Dag->TII)                       ? First
                                                                   : None);
}

void PI32V2SchedStrategy::schedNode(SUnit *SU, bool IsTopNode) {
  // the instruction at either end, if it waits for the other half of a pair
  const SUnit *&Last = IsTopNode ? TopLast : BotLast;
  Kind K = Kinds.empty() ? None : Kinds[SU->NodeNum];
  if (Last && pairs(*SU, *Last, IsTopNode))
    Last = nullptr;
  else
    Last = K == (IsTopNode ? First : Second) ? SU : nullptr;
  GenericScheduler::schedNode(SU, IsTopNode);
}

// Whether SU makes a pair with the instruction scheduled last at that end.
bool PI32V2SchedStrategy::pairs(const SUnit &SU, const SUnit &Last,
                                bool AtTop) const {
  if (Kinds[SU.NodeNum] != (AtTop ? Second : First))
    return false;
  // SU was ready, so nothing else is between the two
  const SUnit &A = AtTop ? Last : SU, &B = AtTop ? SU : Last;
  return none_of(B.Preds, [&](const SDep &D) {
    return D.getSUnit() == &A && D.isAssignedRegDep();
  });
}

// Whether SU is all that a load or store before it still waits for, scheduling
// bottom-up: the use of a loaded value then comes before the instructions that
// can be paired with the load, which would otherwise be used up below it.
bool PI32V2SchedStrategy::exposes(const SUnit &SU) const {
  return any_of(SU.Preds, [&](const SDep &D) {
    const SUnit &N = *D.getSUnit();
    return !D.isWeak() && !N.isBoundaryNode() && Kinds[N.NodeNum] == Second &&
           N.NumSuccsLeft == 1;
  });
}

// Whether SU is the better one to schedule next at one end of the region: it is
// the missing half of a pair there, or, with none begun, the half that starts
// one while Other, the other half, is ready to follow it.
bool PI32V2SchedStrategy::prefers(const SUnit &SU, const SUnit &Other,
                                  bool AtTop) const {
  if (const SUnit *Last = AtTop ? TopLast : BotLast)
    return pairs(SU, *Last, AtTop) && !pairs(Other, *Last, AtTop);
  Kind Start = AtTop ? First : Second, End = AtTop ? Second : First;
  if (Kinds[Other.NodeNum] != End)
    return false;
  if (Kinds[SU.NodeNum] == Start)
    return true;
  return !AtTop && exposes(SU) && !exposes(Other);
}

bool PI32V2SchedStrategy::tryCandidate(SchedCandidate &Cand,
                                       SchedCandidate &TryCand,
                                       SchedBoundary *Zone) const {
  if (!Cand.isValid() || !Zone || Kinds.empty())
    return GenericScheduler::tryCandidate(Cand, TryCand, Zone);
  // physical registers and the limits on register pressure first, as there
  if (tryBiasPhysRegs(TryCand, Cand, Zone, RegionPolicy.BiasPRegsExtra))
    return TryCand.Reason != NoCand;
  if (DAG->isTrackingPressure() &&
      (tryPressure(TryCand.RPDelta.Excess, Cand.RPDelta.Excess, TryCand, Cand,
                   RegExcess, TRI, DAG->MF) ||
       tryPressure(TryCand.RPDelta.CriticalMax, Cand.RPDelta.CriticalMax,
                   TryCand, Cand, RegCritical, TRI, DAG->MF)))
    return TryCand.Reason != NoCand;
  if (tryGreater(prefers(*TryCand.SU, *Cand.SU, TryCand.AtTop),
                 prefers(*Cand.SU, *TryCand.SU, Cand.AtTop), TryCand, Cand,
                 Cluster))
    return TryCand.Reason != NoCand;
  return GenericScheduler::tryCandidate(Cand, TryCand, Zone);
}
