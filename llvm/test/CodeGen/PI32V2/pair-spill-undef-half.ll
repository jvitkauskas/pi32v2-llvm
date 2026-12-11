; RUN: llc -mtriple=pi32v2 -mcpu=r3 -O2 -verify-machineinstrs < %s | FileCheck %s
;
; The register coalescer may pack two unrelated 32-bit values into one register
; pair, with one half undefined. The half's COPY then carries an implicit-def of
; the whole pair. When the pair is spilled, PI32V2ExpandPairFrame splits STP_FI
; into two word stores. If only the second store reads the pair, and frame index
; elimination drops the implicit operands, machine copy propagation sees no
; reader of the half's register, deletes the COPY, and the other half's store
; reads a register nothing defines:
;   *** Bad machine code: Using an undefined physical register ***
; Reduced with llvm-reduce from a C function. Each word store now reads the whole
; pair and keeps its undef flag.

; CHECK-LABEL: pair_half_undef:

declare fastcc i64 @div64(i64)

define fastcc i32 @pair_half_undef(i32 %s, i64 %x, i1 %c1, ptr %p, i32 %n, i1 %c2, ptr %q2) #0 {
entry:
  %v = load i64, ptr %p, align 4
  %dec = sub i64 %v, 1
  %zero = icmp eq i64 %v, 0
  br i1 %zero, label %ret, label %nonzero

ret:
  %r = phi i32 [ 0, %store ], [ 0, %divide ], [ 0, %join ], [ 0, %by_status ], [ 0, %entry ]
  ret i32 %r

nonzero:
  %xzero = icmp eq i64 %x, 0
  br i1 %xzero, label %join, label %counted

counted:
  %unused = call fastcc i32 @count()
  %s64 = zext i32 %s to i64
  br i1 %c1, label %join, label %by_status

by_status:
  switch i32 %s, label %other [
    i32 2, label %join
    i32 4, label %ret
  ]

other:
  br i1 %c2, label %divide, label %join

divide:
  %q = call fastcc i64 @div64(i64 %dec)
  br label %ret

join:
  %m = phi i64 [ 1, %other ], [ 1, %nonzero ], [ %s64, %counted ], [ 0, %by_status ]
  %cand = phi i64 [ 16, %other ], [ 0, %nonzero ], [ 0, %counted ], [ %x, %by_status ]
  %n64 = zext i32 %n to i64
  %n2 = shl i64 %n64, 1
  %lt = icmp ult i64 %cand, %n2
  br i1 %lt, label %ret, label %store

store:
  %m2 = shl i64 %m, 1
  store i64 %m2, ptr %q2, align 4
  store i64 %v, ptr %p, align 4
  br label %ret

}

declare fastcc i32 @count()

attributes #0 = { minsize }
