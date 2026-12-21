//===-- PI32V2ISelDAGToDAG.cpp - PI32V2 instruction selection -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/PI32V2BaseInfo.h"
#include "MCTargetDesc/PI32V2MCTargetDesc.h"
#include "PI32V2.h"
#include "PI32V2Subtarget.h"
#include "llvm/Support/KnownBits.h"
#include "PI32V2TargetMachine.h"
#include "llvm/CodeGen/SelectionDAGISel.h"
#include "llvm/Support/MathExtras.h"

using namespace llvm;

#define DEBUG_TYPE "pi32v2-isel"
#define PASS_NAME "PI32V2 DAG->DAG Pattern Instruction Selection"

namespace {
class PI32V2DAGToDAGISel : public SelectionDAGISel {
public:
  PI32V2DAGToDAGISel(PI32V2TargetMachine &TM, CodeGenOptLevel OptLevel)
      : SelectionDAGISel(TM, OptLevel) {}

  bool runOnMachineFunction(MachineFunction &MF) override {
    Subtarget = &MF.getSubtarget<PI32V2Subtarget>();
    return SelectionDAGISel::runOnMachineFunction(MF);
  }

  void Select(SDNode *N) override;
  // An inline asm memory operand: its address in a register, printed as
  // [rN+0] (PI32V2AsmPrinter).
  bool SelectInlineAsmMemoryOperand(const SDValue &Op,
                                    InlineAsm::ConstraintCode ConstraintID,
                                    std::vector<SDValue> &OutOps) override {
    OutOps.push_back(Op);
    return false;
  }
  bool tryFloor(SDNode *N);
  bool tryFPMinMax(SDNode *N);
  bool tryInsert(SDNode *N);
  bool tryMulAcc(SDNode *N);
  SDValue makePair(SDValue Lo, SDValue Hi, const SDLoc &DL);

  // A stack slot, plus a constant.
  bool selectAddrFI(SDValue Addr, SDValue &Base, SDValue &Off);
  // A register plus an offset that the access's form holds (simm9 times the
  // access size); anything else is a register with offset 0.
  bool selectAddr(SDValue Addr, SDValue &Base, SDValue &Off, int Scale,
                  unsigned Bits = 9);
  bool selectAddrW(SDValue A, SDValue &B, SDValue &O) {
    return selectAddr(A, B, O, 4);
  }
  bool selectAddrH(SDValue A, SDValue &B, SDValue &O) {
    return selectAddr(A, B, O, 2);
  }
  bool selectAddrB(SDValue A, SDValue &B, SDValue &O) {
    return selectAddr(A, B, O, 1);
  }
  // sp plus a constant (an outgoing argument's slot): the [sp+n] forms,
  // n a multiple of the access size up to Max.
  bool selectAddrSP(SDValue A, SDValue &O, int Scale, int64_t Max) {
    SDValue Root = A;
    int64_t C = 0;
    if (CurDAG->isBaseWithConstantOffset(A)) {
      Root = A.getOperand(0);
      C = cast<ConstantSDNode>(A.getOperand(1))->getSExtValue();
    }
    if (Root.getOpcode() != ISD::CopyFromReg ||
        cast<RegisterSDNode>(Root.getOperand(1))->getReg() != PI32V2::SP ||
        C < 0 || C > Max || C % Scale)
      return false;
    O = CurDAG->getTargetConstant(C, SDLoc(A), MVT::i32);
    return true;
  }
  bool selectAddrSPW(SDValue A, SDValue &O) { return selectAddrSP(A, O, 4, 4092); }
  bool selectAddrSPH(SDValue A, SDValue &O) { return selectAddrSP(A, O, 2, 2046); }
  bool selectAddrSPB(SDValue A, SDValue &O) { return selectAddrSP(A, O, 1, 4095); }
  // The memory read-modify-write forms: a register plus a word offset in 6
  // bits ([r+n] |= ..., n in -128..124).
  bool selectAddrRMW(SDValue A, SDValue &B, SDValue &O) {
    // not at sp (outgoing arguments): [sp+n] = r is shorter than sp in a
    // register and the constant store
    SDValue Root = CurDAG->isBaseWithConstantOffset(A) ? A.getOperand(0) : A;
    if (Root.getOpcode() == ISD::CopyFromReg &&
        cast<RegisterSDNode>(Root.getOperand(1))->getReg() == PI32V2::SP)
      return false;
    return selectAddr(A, B, O, 4, 6);
  }

private:
  const PI32V2Subtarget *Subtarget = nullptr;

#include "PI32V2GenDAGISel.inc"
};

class PI32V2DAGToDAGISelLegacy : public SelectionDAGISelLegacy {
public:
  static char ID;
  PI32V2DAGToDAGISelLegacy(PI32V2TargetMachine &TM, CodeGenOptLevel OptLevel)
      : SelectionDAGISelLegacy(
            ID, std::make_unique<PI32V2DAGToDAGISel>(TM, OptLevel)) {}
};
} // namespace

char PI32V2DAGToDAGISelLegacy::ID = 0;

INITIALIZE_PASS(PI32V2DAGToDAGISelLegacy, DEBUG_TYPE, PASS_NAME, false, false)

FunctionPass *llvm::createPI32V2ISelDag(PI32V2TargetMachine &TM,
                                        CodeGenOptLevel OptLevel) {
  return new PI32V2DAGToDAGISelLegacy(TM, OptLevel);
}

static bool isFrameAddr(SDValue Addr) {
  if (isa<FrameIndexSDNode>(Addr))
    return true;
  return Addr.getOpcode() == ISD::ADD &&
         isa<FrameIndexSDNode>(Addr.getOperand(0)) &&
         isa<ConstantSDNode>(Addr.getOperand(1));
}

bool PI32V2DAGToDAGISel::selectAddrFI(SDValue Addr, SDValue &Base,
                                      SDValue &Off) {
  SDLoc DL(Addr);
  if (auto *FI = dyn_cast<FrameIndexSDNode>(Addr)) {
    Base = CurDAG->getTargetFrameIndex(FI->getIndex(), MVT::i32);
    Off = CurDAG->getTargetConstant(0, DL, MVT::i32);
    return true;
  }
  if (!isFrameAddr(Addr))
    return false;
  auto *FI = cast<FrameIndexSDNode>(Addr.getOperand(0));
  Base = CurDAG->getTargetFrameIndex(FI->getIndex(), MVT::i32);
  Off = CurDAG->getSignedTargetConstant(
      cast<ConstantSDNode>(Addr.getOperand(1))->getSExtValue(), DL, MVT::i32);
  return true;
}

bool PI32V2DAGToDAGISel::selectAddr(SDValue Addr, SDValue &Base, SDValue &Off,
                                    int Scale, unsigned Bits) {
  if (isFrameAddr(Addr))
    return false;
  SDLoc DL(Addr);
  // Keep the aligned portion of an OR address in one register and use the
  // low displacement in the access.  In particular, GPIO port addresses
  // (p << 6) | (0x50000 + k) can share (p << 6) | 0x50000.
  // This does not assume that the variable part is disjoint from the high
  // constant: only the low six bits must be zero.
  if (Addr.getOpcode() == ISD::OR &&
      Addr.getValueType() == MVT::i32) {
    if (auto *C = dyn_cast<ConstantSDNode>(Addr.getOperand(1))) {
      uint32_t V = C->getZExtValue();
      unsigned Low = V & 63;
      if (Low && (V & ~63u) && !PI32V2::modImmRawFor(V).has_value() &&
          Low % Scale == 0 && isIntN(Bits, Low / Scale) &&
          CurDAG->MaskedValueIsZero(Addr.getOperand(0), APInt(32, 63)) &&
          PI32V2::modImmRawFor(V & ~63u).has_value()) {
        SDValue High(CurDAG->getMachineNode(
            PI32V2::LI_MODIMM, DL, MVT::i32,
            CurDAG->getTargetConstant(V & ~63u, DL, MVT::i32)), 0);
        Base = SDValue(CurDAG->getMachineNode(
            PI32V2::OR_RRR, DL, MVT::i32, Addr.getOperand(0), High), 0);
        Off = CurDAG->getTargetConstant(Low, DL, MVT::i32);
        return true;
      }
    }
  }
  if (CurDAG->isBaseWithConstantOffset(Addr) &&
      !isa<FrameIndexSDNode>(Addr.getOperand(0))) {
    int64_t C = cast<ConstantSDNode>(Addr.getOperand(1))->getSExtValue();
    if (C % Scale == 0 && isIntN(Bits, C / Scale)) {
      Base = Addr.getOperand(0);
      Off = CurDAG->getSignedTargetConstant(C, DL, MVT::i32);
      return true;
    }
  }
  Base = Addr;
  Off = CurDAG->getTargetConstant(0, DL, MVT::i32);
  return true;
}

// For i = (int)x and f = (float)i, recognize i - (x < f) and
// x < f ? f - 1 : f. A defined conversion implies x is in range, and
// every binary32 value with a fractional part rounds to an exactly
// representable integer. Keep the integer round trip for -0 -> +0.
bool PI32V2DAGToDAGISel::tryFloor(SDNode *N) {
  if (!Subtarget->hasFPRev1())
    return false;
  bool Int = N->getOpcode() == ISD::SUB;
  bool Cast = N->getOpcode() == ISD::FP_TO_SINT;
  SDValue Sel(N, 0);
  if (Int || Cast)
    Sel = N->getOperand(Int ? 1 : 0);
  if (Sel.getOpcode() != PI32V2ISD::SELECT_CC)
    return false;
  unsigned Cond = Sel.getConstantOperandVal(4);
  if (Cond != (PI32V2::SelectFloat | ISD::SETOLT) &&
      Cond != (PI32V2::SelectFloat | ISD::SETLT))
    return false;
  SDValue X = Sel.getOperand(0), F = Sel.getOperand(1);
  if (X.getValueType() != MVT::f32)
    return false;
  auto IsCast = [X](SDValue V) {
    return V.getOpcode() == ISD::FP_TO_SINT && V.getValueType() == MVT::i32 &&
           V.getOperand(0) == X;
  };
  // The combiner may already have turned the round trip into ftrunc.
  bool Trunc = F.getOpcode() == ISD::FTRUNC && F.getOperand(0) == X;
  if (!Trunc && (F.getOpcode() != ISD::SINT_TO_FP || !IsCast(F.getOperand(0))))
    return false;
  SDValue T = Sel.getOperand(2), E = Sel.getOperand(3);
  if (Int) {
    if (!IsCast(N->getOperand(0)) || !isOneConstant(T) || !isNullConstant(E))
      return false;
  } else {
    if (E != F || T.getOpcode() != ISD::FADD || T.getOperand(0) != F ||
        !isa<ConstantFPSDNode>(T.getOperand(1)) ||
        !cast<ConstantFPSDNode>(T.getOperand(1))->isExactlyValue(-1.0))
      return false;
  }
  // For a final signed cast, reuse the integer floor. The rounded
  // binary32 input gives an exact integer and its zero sign is immaterial.
  if (Int || Cast)
    CurDAG->SelectNodeTo(N, PI32V2::FTOI_FLOOR_RR, MVT::i32, X);
  else if (Trunc)
    CurDAG->SelectNodeTo(N, PI32V2::FTOF_FLOOR_RR, MVT::f32, X);
  else {
    SDLoc DL(N);
    SDValue Floor(CurDAG->getMachineNode(PI32V2::FTOI_FLOOR_RR, DL, MVT::i32, X),
                  0);
    CurDAG->SelectNodeTo(N, PI32V2::ITOF_RR, MVT::f32, Floor);
  }
  return true;
}

// For x < K ? x : K (and the greater-than counterpart), a NaN x
// selects K, just as fmin/fmax pick the numeric operand. On a zero tie
// strict comparisons select K, inclusive ones X. For the latter K must
// have the other zero sign so the instruction preserves X on a tie.
bool PI32V2DAGToDAGISel::tryFPMinMax(SDNode *N) {
  if (!Subtarget->hasFPRev1() || N->getValueType(0) != MVT::f32)
    return false;
  SDValue X = N->getOperand(0), K = N->getOperand(1);
  if (N->getOperand(2) != X || N->getOperand(3) != K)
    return false;
  if (X.getValueType() != MVT::f32)
    return false;
  unsigned CC = N->getConstantOperandVal(4) & ~PI32V2::SelectFloat;
  bool IsMax = CC == ISD::SETOGT || CC == ISD::SETGT ||
               CC == ISD::SETOGE || CC == ISD::SETGE;
  if (!IsMax && CC != ISD::SETOLT && CC != ISD::SETLT &&
      CC != ISD::SETOLE && CC != ISD::SETLE)
    return false;
  bool Inclusive = CC == ISD::SETOGE || CC == ISD::SETGE ||
                   CC == ISD::SETOLE || CC == ISD::SETLE;
  auto *C = dyn_cast<ConstantFPSDNode>(K);
  if (!C || !C->getValueAPF().isFinite())
    return false;
  if (C->isZero() && C->isNegative() == (IsMax != Inclusive))
    return false;
  CurDAG->SelectNodeTo(N, IsMax ? PI32V2::FMAX_RRR : PI32V2::FMIN_RRR,
                       MVT::f32, X, K);
  return true;
}

// (a & ~M) | Y with M one run of bits and Y inside it: a field insert,
// `a <= insert(s, p:position, l:length)`, 4 bytes where the mask, the shift
// and the or take 6 or more. The value is the low l bits of s, so the shift of
// the field into place and its mask are not needed.
bool PI32V2DAGToDAGISel::tryInsert(SDNode *N) {
  if (N->getValueType(0) != MVT::i32)
    return false;
  for (unsigned I = 0; I < 2; ++I) {
    SDValue X = N->getOperand(I), Y = N->getOperand(1 - I);
    if (X.getOpcode() != ISD::AND || !isa<ConstantSDNode>(X.getOperand(1)))
      continue;
    uint32_t M = ~uint32_t(X.getConstantOperandVal(1));
    if (!M || !isShiftedMask_32(M))
      continue;
    unsigned P = llvm::countr_zero(M), L = llvm::popcount(M);
    // Lengths 1..31 are encodable, including fields ending at bit 31.
    // Leave constant bit sets and clears to the immediate forms.
    if (L == 32 || (L == 1 && isa<ConstantSDNode>(Y)) ||
        !CurDAG->MaskedValueIsZero(Y, APInt(32, ~M)))
      continue;
    // The field of Y at P: a shift left by P gives the value itself, an and
    // that keeps the field's bits is no change to it.
    SDValue S = Y;
    if (S.getOpcode() == ISD::AND && isa<ConstantSDNode>(S.getOperand(1)) &&
        (uint32_t(S.getConstantOperandVal(1)) & M) == M)
      S = S.getOperand(0);
    SDLoc DL(N);
    if (P == 0) {
      // the low L bits of S go in
    } else if (S.getOpcode() == ISD::SHL &&
               isa<ConstantSDNode>(S.getOperand(1)) &&
               S.getConstantOperandVal(1) == P) {
      S = S.getOperand(0);
      // If the masked base is needed elsewhere, let the next loop reuse
      // it and fold the source mask into a narrower insert instead.
      if (P + L == 32 && !X.hasOneUse() && S.getOpcode() == ISD::AND)
        continue;
    } else {
      // For single bits and top fields, only fold when we can eliminate
      // the shift. Adding a right shift loses the size advantage.
      if (L == 1 || P + L == 32)
        continue;
      S = SDValue(CurDAG->getMachineNode(
                      PI32V2::LSR_RRI_L, DL, MVT::i32, S,
                      CurDAG->getTargetConstant(P, DL, MVT::i32)),
                  0);
    }
    SDValue Ops[] = {X.getOperand(0), S,
                     CurDAG->getTargetConstant(P, DL, MVT::i32),
                     CurDAG->getTargetConstant(L, DL, MVT::i32)};
    ReplaceNode(N, CurDAG->getMachineNode(PI32V2::INSERT_RRII, DL, MVT::i32,
                                          Ops));
    return true;
  }
  // X | field: the field of Y, masked to its width, into zero bits of X
  // (`(b & 0x7f) << 7`, `(b << 7) & 0x3f80`): the mask is not needed
  for (unsigned I = 0; I < 2; ++I) {
    SDValue X = N->getOperand(I), Y = N->getOperand(1 - I);
    SDValue B;
    uint32_t M = 0;
    unsigned P = 0;
    if (Y.getOpcode() == ISD::AND && isa<ConstantSDNode>(Y.getOperand(1)) &&
        Y.getOperand(0).getOpcode() == ISD::SHL &&
        isa<ConstantSDNode>(Y.getOperand(0).getOperand(1))) {
      M = Y.getConstantOperandVal(1);
      P = Y.getOperand(0).getConstantOperandVal(1);
      B = Y.getOperand(0).getOperand(0);
    } else if (Y.getOpcode() == ISD::SHL &&
               isa<ConstantSDNode>(Y.getOperand(1)) &&
               Y.getOperand(0).getOpcode() == ISD::AND &&
               isa<ConstantSDNode>(Y.getOperand(0).getOperand(1))) {
      P = Y.getConstantOperandVal(1);
      uint32_t Low = Y.getOperand(0).getConstantOperandVal(1);
      if (P >= 32 || !isMask_32(Low))
        continue;
      M = Low << P; // (the bits shifted out do not matter)
      B = Y.getOperand(0).getOperand(0);
      if (popcount(Low) + P > 32)
        continue;
    } else if (Y.getOpcode() == ISD::SHL &&
               isa<ConstantSDNode>(Y.getOperand(1)) && X.hasOneUse() &&
               !isa<ConstantSDNode>(X)) {
      // Plain X | (B << P) into known-zero bits of X (byte/halfword packing,
      // top fields): 1 instruction (4 B, pairs with #) instead of shl + or.
      // A constant X would first need a register: shl + or is shorter.
      P = Y.getConstantOperandVal(1);
      if (P == 0 || P >= 32)
        continue;
      B = Y.getOperand(0);
      KnownBits KnownB = CurDAG->computeKnownBits(B);
      unsigned Active = 32 - KnownB.countMinLeadingZeros();
      if (Active == 0)
        continue;
      unsigned L = std::min(Active, 32 - P);
      if (L == 1 && isa<ConstantSDNode>(B))
        continue;
      M = (L == 32 ? ~0u : ((1u << L) - 1u)) << P;
    } else
      continue;
    if (!M || !isShiftedMask_32(M) || P >= 32 ||
        unsigned(llvm::countr_zero(M)) != P)
      continue;
    unsigned L = llvm::popcount(M);
    if (L == 32 || !CurDAG->MaskedValueIsZero(X, APInt(32, M)))
      continue;
    SDLoc DL(N);
    SDValue Ops[] = {X, B, CurDAG->getTargetConstant(P, DL, MVT::i32),
                     CurDAG->getTargetConstant(L, DL, MVT::i32)};
    ReplaceNode(N, CurDAG->getMachineNode(PI32V2::INSERT_RRII, DL, MVT::i32,
                                          Ops));
    return true;
  }
  return false;
}

SDValue PI32V2DAGToDAGISel::makePair(SDValue Lo, SDValue Hi, const SDLoc &DL) {
  SDValue Ops[] = {
      CurDAG->getTargetConstant(PI32V2::GPRPairRegClassID, DL, MVT::i32), Lo,
      CurDAG->getTargetConstant(PI32V2::sub_lo, DL, MVT::i32), Hi,
      CurDAG->getTargetConstant(PI32V2::sub_hi, DL, MVT::i32)};
  return SDValue(
      CurDAG->getMachineNode(TargetOpcode::REG_SEQUENCE, DL, MVT::i64, Ops), 0);
}

// A full product added to or subtracted from a pair after i64 legalization.
// The low half supplies the carry and the high half ends the chain.
bool PI32V2DAGToDAGISel::tryMulAcc(SDNode *N) {
  if (N->getValueType(0) != MVT::i32 || !SDValue(N, 1).use_empty())
    return false;
  SDValue Carry = N->getOperand(2);
  bool Sub = N->getOpcode() == ISD::SUBE;
  if (Carry.getOpcode() != (Sub ? ISD::SUBC : ISD::ADDC) || !Carry.hasOneUse())
    return false;
  SDValue Low(Carry.getNode(), 0);
  if (Low.use_empty())
    return false;

  // For subtraction the product must be on the right in both halves.
  for (unsigned I = Sub ? 1 : 0; I < 2; ++I) {
    SDValue Product = Low.getOperand(I);
    if ((Product.getOpcode() != ISD::SMUL_LOHI &&
         Product.getOpcode() != ISD::UMUL_LOHI) ||
        Product.getResNo() != 0 || !Product.hasOneUse() ||
        !Product.getValue(1).hasOneUse())
      continue;
    unsigned J = N->getOperand(0) == Product.getValue(1) ? 0 : 1;
    if ((Sub && J != 1) || N->getOperand(J) != Product.getValue(1))
      continue;

    // Avoid materializing an accumulator for an immediate add, except
    // for the power-of-two biases used in fixed-point rounding.
    SDValue Lo = Low.getOperand(1 - I), Hi = N->getOperand(1 - J);
    if (isa<ConstantSDNode>(Lo) || isa<ConstantSDNode>(Hi)) {
      auto *Bias = dyn_cast<ConstantSDNode>(Lo);
      if (Sub || !Bias || !isNullConstant(Hi) ||
          !isPowerOf2_32(Bias->getZExtValue()))
        continue;
    }
    // Replacing Low must not make the accumulator depend on the result.
    if (Hi == Low || Low.getNode()->isPredecessorOf(Hi.getNode()))
      continue;

    SDLoc DL(N);
    bool Signed = Product.getOpcode() == ISD::SMUL_LOHI;
    unsigned Opc = Sub ? (Signed ? PI32V2::MSUB_S_PRR : PI32V2::MSUB_U_PRR)
                       : (Signed ? PI32V2::MADD_S_PRR : PI32V2::MADD_U_PRR);
    SDValue Pair(CurDAG->getMachineNode(Opc, DL, MVT::i64, makePair(Lo, Hi, DL),
                                        Product.getOperand(0),
                                        Product.getOperand(1)),
                 0);
    ReplaceUses(Low, CurDAG->getTargetExtractSubreg(PI32V2::sub_lo, DL,
                                                    MVT::i32, Pair));
    ReplaceUses(SDValue(N, 0), CurDAG->getTargetExtractSubreg(
                                   PI32V2::sub_hi, DL, MVT::i32, Pair));
    CurDAG->RemoveDeadNode(N);
    return true;
  }
  return false;
}

void PI32V2DAGToDAGISel::Select(SDNode *N) {
  if (N->isMachineOpcode()) {
    N->setNodeId(-1);
    return;
  }
  if (N->getOpcode() == ISD::FrameIndex) {
    // The address of a stack slot: sp + n, when the frame is laid out.
    SDLoc DL(N);
    int FI = cast<FrameIndexSDNode>(N)->getIndex();
    SDValue TFI = CurDAG->getTargetFrameIndex(FI, MVT::i32);
    ReplaceNode(N, CurDAG->getMachineNode(
                       PI32V2::ADDR_FI, DL, MVT::i32, TFI,
                       CurDAG->getTargetConstant(0, DL, MVT::i32)));
    return;
  }
  if (auto *LD = dyn_cast<LoadSDNode>(N);
      LD && (LD->getAddressingMode() == ISD::POST_INC ||
             LD->getAddressingMode() == ISD::PRE_INC)) {
    // value, new base, chain = [b++=n]
    bool S = LD->getExtensionType() == ISD::SEXTLOAD;
    bool Pre = LD->getAddressingMode() == ISD::PRE_INC;
    unsigned Opc;
    switch (LD->getMemoryVT().getSimpleVT().SimpleTy) {
    case MVT::i8:
      Opc = S ? (Pre ? PI32V2::LDBS_PRE : PI32V2::LDBS_POST)
              : (Pre ? PI32V2::LDBU_PRE : PI32V2::LDBU_POST);
      break;
    case MVT::i16:
      Opc = S ? (Pre ? PI32V2::LDHS_PRE : PI32V2::LDHS_POST)
              : (Pre ? PI32V2::LDHU_PRE : PI32V2::LDHU_POST);
      break;
    default: Opc = Pre ? PI32V2::LDW_PRE : PI32V2::LDW_POST; break;
    }
    SDLoc DL(N);
    SDValue Step = CurDAG->getSignedTargetConstant(
        cast<ConstantSDNode>(LD->getOffset())->getSExtValue(), DL, MVT::i32);
    MachineSDNode *M = CurDAG->getMachineNode(
        Opc, DL, LD->getValueType(0), MVT::i32, MVT::Other,
        {LD->getBasePtr(), Step, LD->getChain()});
    CurDAG->setNodeMemRefs(M, {LD->getMemOperand()});
    ReplaceNode(N, M);
    return;
  }
  if (auto *ST = dyn_cast<StoreSDNode>(N);
      ST && (ST->getAddressingMode() == ISD::POST_INC ||
             ST->getAddressingMode() == ISD::PRE_INC)) {
    // new base, chain = ([b++=n] = v)
    bool Pre = ST->getAddressingMode() == ISD::PRE_INC;
    unsigned Opc;
    switch (ST->getMemoryVT().getSimpleVT().SimpleTy) {
    case MVT::i8: Opc = Pre ? PI32V2::STB_PRE : PI32V2::STB_POST; break;
    case MVT::i16: Opc = Pre ? PI32V2::STH_PRE : PI32V2::STH_POST; break;
    default: Opc = Pre ? PI32V2::STW_PRE : PI32V2::STW_POST; break;
    }
    SDLoc DL(N);
    SDValue Step = CurDAG->getSignedTargetConstant(
        cast<ConstantSDNode>(ST->getOffset())->getSExtValue(), DL, MVT::i32);
    MachineSDNode *M = CurDAG->getMachineNode(
        Opc, DL, MVT::i32, MVT::Other,
        {ST->getBasePtr(), Step, ST->getValue(), ST->getChain()});
    CurDAG->setNodeMemRefs(M, {ST->getMemOperand()});
    ReplaceNode(N, M);
    return;
  }
  if (N->getOpcode() == PI32V2ISD::CMP64) {
    // psr after a 64-bit subtract. A small constant is added negated: that
    // sets C the same unless it is 0.
    SDLoc DL(N);
    SDVTList Sub = CurDAG->getVTList(MVT::i32, MVT::Glue);
    SDValue ALo = N->getOperand(0), BLo = N->getOperand(1);
    auto *C = dyn_cast<ConstantSDNode>(BLo);
    int64_t Neg = C ? -int64_t(C->getSExtValue()) : 0;
    bool Imm = Neg && isInt<14>(Neg);
    if (Imm)
      BLo = CurDAG->getSignedTargetConstant(Neg, DL, MVT::i32);
    SDNode *Lo = CurDAG->getMachineNode(
        Imm ? PI32V2::ADD_S14_RRI : PI32V2::SUB_RRR_L, DL, Sub, {ALo, BLo});
    SDNode *Hi = CurDAG->getMachineNode(
        PI32V2::SUBC_RRR, DL, Sub,
        {N->getOperand(2), N->getOperand(3), SDValue(Lo, 1)});
    SDNode *F = CurDAG->getMachineNode(
        PI32V2::MOV_R_SR, DL, MVT::i32,
        CurDAG->getRegister(PI32V2::PSR, MVT::i32), SDValue(Hi, 1));
    ReplaceNode(N, F);
    return;
  }
  if (N->getOpcode() == PI32V2ISD::UDIV64 ||
      N->getOpcode() == PI32V2ISD::SDIV64 ||
      N->getOpcode() == PI32V2ISD::SHL64 ||
      N->getOpcode() == PI32V2ISD::SRL64 ||
      N->getOpcode() == PI32V2ISD::SRA64 ||
      N->getOpcode() == PI32V2ISD::ROR64) {
    // the dividend as a register pair, the quotient a pair
    SDLoc DL(N);
    SDValue X = makePair(N->getOperand(0), N->getOperand(1), DL);
    unsigned Opc;
    switch (N->getOpcode()) {
    case PI32V2ISD::UDIV64: Opc = PI32V2::DIV_U_PPR; break;
    case PI32V2ISD::SDIV64: Opc = PI32V2::DIV_S_PPR; break;
    case PI32V2ISD::SHL64: Opc = PI32V2::LSL_PAIR_R; break;
    case PI32V2ISD::SRL64: Opc = PI32V2::LSR_PAIR_R; break;
    case PI32V2ISD::SRA64: Opc = PI32V2::ASR_PAIR_R; break;
    default: Opc = PI32V2::ROR_PR; break;
    }
    SDValue Count = N->getOperand(2);
    if (auto *C = dyn_cast<ConstantSDNode>(Count);
        C && Opc != PI32V2::DIV_U_PPR && Opc != PI32V2::DIV_S_PPR) {
      Opc = Opc == PI32V2::LSL_PAIR_R   ? PI32V2::LSL_PAIR_I
            : Opc == PI32V2::LSR_PAIR_R ? PI32V2::LSR_PAIR_I
            : Opc == PI32V2::ASR_PAIR_R ? PI32V2::ASR_PAIR_I
                                        : PI32V2::ROR_PI;
      Count = CurDAG->getTargetConstant(C->getZExtValue() & 63, DL, MVT::i32);
    }
    SDValue Q(CurDAG->getMachineNode(Opc, DL, MVT::i64, X, Count), 0);
    if (!SDValue(N, 0).use_empty())
      ReplaceUses(SDValue(N, 0), CurDAG->getTargetExtractSubreg(
                                     PI32V2::sub_lo, DL, MVT::i32, Q));
    if (!SDValue(N, 1).use_empty())
      ReplaceUses(SDValue(N, 1), CurDAG->getTargetExtractSubreg(
                                     PI32V2::sub_hi, DL, MVT::i32, Q));
    CurDAG->RemoveDeadNode(N);
    return;
  }
  if (N->getOpcode() == PI32V2ISD::BRJT) {
    SDLoc DL(N);
    SDNode *M = CurDAG->getMachineNode(
        PI32V2::PseudoBRJT, DL, MVT::i32, MVT::i32, MVT::Other,
        {N->getOperand(1), N->getOperand(2), N->getOperand(0)});
    ReplaceUses(SDValue(N, 0), SDValue(M, 2));
    CurDAG->RemoveDeadNode(N);
    return;
  }
  if (N->getOpcode() == ISD::UMUL_LOHI || N->getOpcode() == ISD::SMUL_LOHI) {
    // r(2n+1)_r(2n) = a * b: the low word in the even register.
    SDLoc DL(N);
    unsigned Opc = N->getOpcode() == ISD::UMUL_LOHI ? PI32V2::MUL_U_PRR
                                                    : PI32V2::MUL_S_PRR;
    SDValue Pair(CurDAG->getMachineNode(Opc, DL, MVT::i64, N->getOperand(0),
                                        N->getOperand(1)),
                 0);
    if (!SDValue(N, 0).use_empty())
      ReplaceUses(SDValue(N, 0), CurDAG->getTargetExtractSubreg(
                                     PI32V2::sub_lo, DL, MVT::i32, Pair));
    if (!SDValue(N, 1).use_empty())
      ReplaceUses(SDValue(N, 1), CurDAG->getTargetExtractSubreg(
                                     PI32V2::sub_hi, DL, MVT::i32, Pair));
    CurDAG->RemoveDeadNode(N);
    return;
  }
  if ((N->getOpcode() == ISD::ADDE || N->getOpcode() == ISD::SUBE) &&
      tryMulAcc(N))
    return;
  if ((N->getOpcode() == PI32V2ISD::SELECT_CC || N->getOpcode() == ISD::SUB ||
       (N->getOpcode() == ISD::FP_TO_SINT && N->getValueType(0) == MVT::i32 &&
        N->getOperand(0).getValueType() == MVT::f32)) &&
      tryFloor(N))
    return;
  if (N->getOpcode() == PI32V2ISD::SELECT_CC && tryFPMinMax(N))
    return;
  // +0.0f has the bit pattern of the integer immediate 0. Materialize
  // it inside the conditional block so it needs no separate register.
  if (N->getOpcode() == PI32V2ISD::SELECT_CC &&
      N->getValueType(0) == MVT::f32 &&
      N->getOperand(0).getValueType() == MVT::f32 &&
      isa<ConstantFPSDNode>(N->getOperand(2)) &&
      cast<ConstantFPSDNode>(N->getOperand(2))->getValueAPF().isPosZero()) {
    SDLoc DL(N);
    SDValue Ops[] = {
        N->getOperand(0), N->getOperand(1),
        CurDAG->getTargetConstant(0, DL, MVT::i32), N->getOperand(3),
        CurDAG->getTargetConstant(N->getConstantOperandVal(4), DL, MVT::i32)};
    CurDAG->SelectNodeTo(N, PI32V2::SELECT_CC_RRI, MVT::f32, Ops);
    return;
  }
  if (N->getOpcode() == ISD::OR && tryInsert(N))
    return;
  SelectCode(N);
}
