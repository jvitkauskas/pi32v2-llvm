//===- PI32V2.cpp ---------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// JieLi's pi32v2 (AC79 series). The relocations are JieLi's linker's, as
// pi32v2-isa docs/LINKER.md section 3 has them: P is the address of the
// instruction's first halfword; an instruction is halfwords in order, each
// little-endian; a branch counts from the end of the instruction in
// halfwords and overwrites its field.
//
//===----------------------------------------------------------------------===//

#include "Symbols.h"
#include "Target.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/MathExtras.h"

using namespace llvm;
using namespace llvm::object;
using namespace llvm::support::endian;
using namespace llvm::ELF;
using namespace lld;
using namespace lld::elf;

namespace {
cl::opt<bool> FarCalls("pi32v2-far-thunks", cl::Hidden,
                       cl::desc("Allow stack-using PI32V2 far call and jump thunks"));

class PI32V2 final : public TargetInfo {
public:
  PI32V2(Ctx &);
  bool needsThunk(RelExpr expr, RelType type, const InputFile *file,
                  uint64_t src, const Symbol &s, int64_t a) const override;
  // Leave 512 KiB of branch reach for alignment and inserted thunks.
  uint32_t getThunkSectionSpacing() const override { return 0x380000; }
  bool inBranchRange(RelType type, uint64_t src, uint64_t dst) const override;
  RelExpr getRelExpr(RelType type, const Symbol &s,
                     const uint8_t *loc) const override;
  void relocate(uint8_t *loc, const Relocation &rel,
                uint64_t val) const override;
};
} // namespace

PI32V2::PI32V2(Ctx &ctx) : TargetInfo(ctx) {
  defaultImageBase = 0;
  needsThunks = FarCalls;
  trapInstr = {0, 0, 0, 0}; // nop
}

bool PI32V2::inBranchRange(RelType type, uint64_t src, uint64_t dst) const {
  // ThunkCreator also tests section ends before aligning the thunk. Use
  // the next halfword for reach, including at the positive range limit.
  // needsThunk and relocate still reject misaligned instruction addresses.
  int64_t d = int64_t(int32_t(alignTo(dst, 2) - src)) - 4;
  return type == R_PI32V2_LONG_JUMP_23M2 && isInt<23>(d);
}

bool PI32V2::needsThunk(RelExpr expr, RelType type, const InputFile *,
                        uint64_t src, const Symbol &s, int64_t a) const {
  // The stub uses a temporary stack slot. Restrict it to function transfers.
  if (!FarCalls || type != R_PI32V2_LONG_JUMP_23M2 || expr != R_PC ||
      !s.isDefined() || !s.isFunc() || a != 0 || ctx.arg.isPic)
    return false;
  uint64_t dst = s.getVA(ctx);
  return !((src | dst) & 1) && !inBranchRange(type, src, dst);
}

RelExpr PI32V2::getRelExpr(RelType type, const Symbol &s,
                           const uint8_t *loc) const {
  switch (type) {
  case R_PI32V2_NONE:
    return R_NONE;
  case R_PI32V2_LONG_JUMP_17M2:
  case R_PI32V2_LONG_JUMP_23M2:
  case R_PI32V2_EXTEND_JUMP_17M2:
  case R_PI32V2_EXTEND_CALL_32M2:
    return R_PC;
  default:
    return R_ABS;
  }
}

static void halfword(uint8_t *loc, unsigned k, uint16_t v) {
  write16le(loc + 2 * k, v);
}

void PI32V2::relocate(uint8_t *loc, const Relocation &rel, uint64_t val) const {
  int64_t v = int64_t(int32_t(val));
  switch (rel.type) {
  case R_PI32V2_LONG_JUMP_17M2:
  case R_PI32V2_LONG_JUMP_23M2:
  case R_PI32V2_EXTEND_JUMP_17M2:
  case R_PI32V2_EXTEND_CALL_32M2: {
    bool ext = rel.type == R_PI32V2_EXTEND_JUMP_17M2 ||
               rel.type == R_PI32V2_EXTEND_CALL_32M2;
    int64_t d = v - (ext ? 6 : 4);
    // A branch to an undefined weak symbol (0) goes to the next instruction, as
    // on ARM: the code around it does not run it, but it cannot reach 0. A call
    // with 32 bits can, and does, as with JieLi's linker.
    if (rel.sym->isUndefined() && rel.type != R_PI32V2_EXTEND_CALL_32M2)
      d = 0;
    checkAlignment(ctx, loc, d, 2, rel);
    d >>= 1;
    if (rel.type == R_PI32V2_LONG_JUMP_17M2) {
      checkInt(ctx, loc, d, 16, rel);
      halfword(loc, 1, d);
    } else if (rel.type == R_PI32V2_LONG_JUMP_23M2) {
      checkInt(ctx, loc, d, 22, rel);
      halfword(loc, 0, (read16le(loc) & 0xFFC0) | ((d >> 16) & 0x3F));
      halfword(loc, 1, d);
    } else if (rel.type == R_PI32V2_EXTEND_JUMP_17M2) {
      checkInt(ctx, loc, d, 16, rel);
      halfword(loc, 2, d);
    } else { // no range check, as JieLi's linker
      halfword(loc, 1, (read16le(loc + 2) & 1) | ((d & 0x7FFF) << 1));
      halfword(loc, 2, d >> 15);
    }
    break;
  }
  case R_PI32V2_MOV_ABS32:
  case R_PI32V2_GOT:
  case R_PI32V2_GOTFUNCDESC:
    halfword(loc, 1, val);
    halfword(loc, 2, val >> 16);
    break;
  case R_PI32V2_MOV_ABS16:
  case R_PI32V2_GOT16:
  case R_PI32V2_GOTFUNCDESC16:
    checkInt(ctx, loc, v, 16, rel);
    halfword(loc, 1, val);
    break;
  case R_PI32V2_ABS8:
    checkIntUInt(ctx, loc, v, 8, rel);
    *loc = val;
    break;
  case R_PI32V2_ABS16:
    checkIntUInt(ctx, loc, v, 16, rel);
    write16le(loc, val);
    break;
  case R_PI32V2_ABS32:
  case R_PI32V2_FUNCDESC:
  case R_PI32V2_FUNCDESCVALUE:
  case R_PI32V2_REL32:
    write32le(loc, val);
    break;
  default:
    Err(ctx) << getErrorLoc(ctx, loc) << "unrecognized relocation "
             << rel.type;
  }
}

void elf::setPI32V2TargetInfo(Ctx &ctx) { ctx.target.reset(new PI32V2(ctx)); }
