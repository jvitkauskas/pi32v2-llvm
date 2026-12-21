//===-- PI32V2InstrInfo.h - PI32V2 instruction info -------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_PI32V2_PI32V2INSTRINFO_H
#define LLVM_LIB_TARGET_PI32V2_PI32V2INSTRINFO_H

#include "PI32V2RegisterInfo.h"
#include "llvm/CodeGen/TargetInstrInfo.h"

#define GET_INSTRINFO_HEADER
#include "PI32V2GenInstrInfo.inc"

namespace llvm {
class PI32V2Subtarget;

class PI32V2InstrInfo : public PI32V2GenInstrInfo {
  const PI32V2RegisterInfo RI;

public:
  explicit PI32V2InstrInfo(const PI32V2Subtarget &STI);

  const PI32V2RegisterInfo &getRegisterInfo() const { return RI; }

  void copyPhysReg(MachineBasicBlock &MBB, MachineBasicBlock::iterator MBBI,
                   const DebugLoc &DL, Register DestReg, Register SrcReg,
                   bool KillSrc, bool RenamableDest = false,
                   bool RenamableSrc = false) const override;
  void storeRegToStackSlot(
      MachineBasicBlock &MBB, MachineBasicBlock::iterator MBBI, Register SrcReg,
      bool isKill, int FrameIndex, const TargetRegisterClass *RC, Register VReg,
      MachineInstr::MIFlag Flags = MachineInstr::NoFlags) const override;
  void loadRegFromStackSlot(
      MachineBasicBlock &MBB, MachineBasicBlock::iterator MBBI,
      Register DestReg, int FrameIdx, const TargetRegisterClass *RC,
      Register VReg, unsigned SubReg = 0,
      MachineInstr::MIFlag Flags = MachineInstr::NoFlags) const override;

  bool analyzeBranch(MachineBasicBlock &MBB, MachineBasicBlock *&TBB,
                     MachineBasicBlock *&FBB,
                     SmallVectorImpl<MachineOperand> &Cond,
                     bool AllowModify) const override;
  unsigned removeBranch(MachineBasicBlock &MBB,
                        int *BytesRemoved = nullptr) const override;
  unsigned insertBranch(MachineBasicBlock &MBB, MachineBasicBlock *TBB,
                        MachineBasicBlock *FBB, ArrayRef<MachineOperand> Cond,
                        const DebugLoc &DL,
                        int *BytesAdded = nullptr) const override;
  bool
  reverseBranchCondition(SmallVectorImpl<MachineOperand> &Cond) const override;
  /// The most bytes an instruction can take once assembled: branch relaxation
  /// and the choice of a switch's table rely on it.
  unsigned getInstSizeInBytes(const MachineInstr &MI) const override;
  InstSizeVerifyMode
  getInstSizeVerifyMode(const MachineInstr &MI) const override;
  unsigned
  getInlineAsmLength(const char *Str, const MCAsmInfo &MAI,
                     const TargetSubtargetInfo *STI = nullptr) const override;
  MachineBasicBlock *getBranchDestBlock(const MachineInstr &MI) const override;
  bool isBranchOffsetInRange(unsigned BranchOpc,
                             int64_t BrOffset) const override;
  bool shouldHoist(const MachineInstr &MI,
                   const MachineLoop *FromLoop) const override;
  bool isReMaterializableImpl(const MachineInstr &MI) const override;
  bool findCommutedOpIndices(const MachineInstr &MI, unsigned &SrcOpIdx1,
                             unsigned &SrcOpIdx2) const override;
  MachineInstr *commuteInstructionImpl(MachineInstr &MI, bool NewMI,
                                       unsigned OpIdx1,
                                       unsigned OpIdx2) const override;

  // The machine outliner (-enable-machine-outliner): a repeated sequence
  // becomes a function, reached with a call (rets is the only register that
  // takes), or with a goto when the sequence ends in a return.
  bool isFunctionSafeToOutlineFrom(MachineFunction &MF,
                                   bool OutlineFromLinkOnceODRs) const override;
  bool shouldOutlineFromFunctionByDefault(MachineFunction &MF) const override;
  outliner::InstrType getOutliningTypeImpl(const MachineModuleInfo &MMI,
                                           MachineBasicBlock::iterator &MIT,
                                           unsigned Flags) const override;
  std::optional<std::unique_ptr<outliner::OutlinedFunction>>
  getOutliningCandidateInfo(
      const MachineModuleInfo &MMI,
      std::vector<outliner::Candidate> &RepeatedSequenceLocs,
      unsigned MinRepeats) const override;
  void buildOutlinedFrame(MachineBasicBlock &MBB, MachineFunction &MF,
                          const outliner::OutlinedFunction &OF) const override;
  MachineBasicBlock::iterator
  insertOutlinedCall(Module &M, MachineBasicBlock &MBB,
                     MachineBasicBlock::iterator &It, MachineFunction &MF,
                     outliner::Candidate &C) const override;

  /// Reg, defined at To until now, is about to be defined at From: a debug
  /// value between the two that names it meant the old contents, and becomes
  /// undefined.
  void endDebugValues(MachineBasicBlock::iterator From,
                      MachineBasicBlock::iterator To, Register Reg) const;
  /// The conditional branch of the inverse condition, or 0.
  static unsigned inverseBranch(unsigned Opc);
  static bool isCondBranch(unsigned Opc) { return inverseBranch(Opc) != 0; }
  /// A memory access pseudo's form with its base written back ([b++=n],
  /// [++b=n]), or 0; Skip is the pseudo's operand the form does not have.
  static bool isShortMemory(const MachineInstr &MI);
  static unsigned postIncForm(unsigned Opc, unsigned &Skip);
};
} // namespace llvm

#endif
