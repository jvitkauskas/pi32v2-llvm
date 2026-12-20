//===-- PI32V2MachineScheduler.h - PI32V2 scheduling strategy ---*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_PI32V2_PI32V2MACHINESCHEDULER_H
#define LLVM_LIB_TARGET_PI32V2_PI32V2MACHINESCHEDULER_H

#include "llvm/ADT/SmallVector.h"
#include "llvm/CodeGen/MachineScheduler.h"

namespace llvm {

class PI32V2SchedStrategy : public GenericScheduler {
public:
  using GenericScheduler::GenericScheduler;
  void initialize(ScheduleDAGMI *Dag) override;
  void schedNode(SUnit *SU, bool IsTopNode) override;

protected:
  bool tryCandidate(SchedCandidate &Cand, SchedCandidate &TryCand,
                    SchedBoundary *Zone) const override;

private:
  // what an instruction can be in a parallel-issue pair
  enum Kind : uint8_t { None, First, Second };
  SmallVector<Kind, 0> Kinds; // by node; empty: pairs are not looked for
  // the last instruction scheduled at either end while it has no other half
  const SUnit *TopLast = nullptr, *BotLast = nullptr;

  bool pairs(const SUnit &SU, const SUnit &Last, bool AtTop) const;
  bool exposes(const SUnit &SU) const;
  bool prefers(const SUnit &SU, const SUnit &Other, bool AtTop) const;
};

} // namespace llvm

#endif
