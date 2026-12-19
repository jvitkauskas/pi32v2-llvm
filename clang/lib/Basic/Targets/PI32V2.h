//===--- PI32V2.h - Declare PI32V2 target feature support -------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// JieLi's pi32v2 (AC79 series). Type sizes and alignments as JieLi's compiler
// has them (pi32v2-isa docs/ABI.md section 2): ILP32, 64-bit types 4-aligned,
// long double is double, char signed, wchar_t int.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LIB_BASIC_TARGETS_PI32V2_H
#define LLVM_CLANG_LIB_BASIC_TARGETS_PI32V2_H

#include "clang/Basic/TargetInfo.h"
#include "clang/Basic/TargetOptions.h"
#include "llvm/Support/Compiler.h"
#include "llvm/TargetParser/Triple.h"

namespace clang {
namespace targets {

class LLVM_LIBRARY_VISIBILITY PI32V2TargetInfo : public TargetInfo {
  std::string CPU = "generic";

public:
  PI32V2TargetInfo(const llvm::Triple &Triple, const TargetOptions &)
      : TargetInfo(Triple) {
    resetDataLayout();
    LongLongAlign = 32;
    DoubleAlign = 32;
    LongDoubleWidth = 64;
    LongDoubleAlign = 32;
    // __int128 exists only with -fforce-enable-int128. Word-aligned then, as
    // the data layout has i128 (and as Rust's i128 is), so a struct holding
    // one is laid out as the backend and Rust lay it out.
    Int128Align = 32;
    LongDoubleFormat = &llvm::APFloat::IEEEdouble();
    SuitableAlign = 32;
    SizeType = UnsignedLong;
    PtrDiffType = SignedLong;
    IntPtrType = SignedLong;
    WCharType = SignedInt;
    MaxAtomicPromoteWidth = 32;
    MaxAtomicInlineWidth = 32; // as JieLi's compiler (read-modify-write ones are __sync_* calls)
    // The assembly has no dialects, and { } open and close its if- and rep-blocks: JieLi's compiler passes
    // them (and |) into the inline-assembly string unchanged, nested ones included.
    NoAsmVariants = true;
  }

  void getTargetDefines(const LangOptions &Opts,
                        MacroBuilder &Builder) const override;
  bool isValidCPUName(StringRef Name) const override;
  void fillValidCPUList(SmallVectorImpl<StringRef> &Values) const override;
  bool setCPU(StringRef Name) override;
  bool hasFeature(StringRef Feature) const override;

  ArrayRef<const char *> getGCCRegNames() const override;
  ArrayRef<TargetInfo::GCCRegAlias> getGCCRegAliases() const override {
    return {};
  }
  // A long long or double variable is word-aligned too, as JieLi's compiler
  // has it: the stack is (pi32v2-isa docs/ABI.md).
  bool allowsLargerPreferedTypeAlignment() const override { return false; }
  BuiltinVaListKind getBuiltinVaListKind() const override {
    return TargetInfo::VoidPtrBuiltinVaList;
  }
  llvm::SmallVector<Builtin::InfosShard> getTargetBuiltins() const override;
  bool validateAsmConstraint(const char *&Name,
                             TargetInfo::ConstraintInfo &Info) const override {
    if (*Name == 'r' || *Name == 'w' || *Name == 'W' ||
        *Name == 'd' || *Name == 'D') {
      Info.setAllowsRegister();
      return true;
    }
    return false;
  }
  std::string_view getClobbers() const override { return ""; }
  bool hasBitIntType() const override { return true; }
  // A landing pad gets the exception in r0 and the selector in r1, as JieLi's
  // compiler has it: where a personality routine puts them (_Unwind_SetGR).
  int getEHDataRegisterNumber(unsigned RegNo) const override {
    return RegNo < 2 ? static_cast<int>(RegNo) : -1;
  }
};
} // namespace targets
} // namespace clang

#endif
