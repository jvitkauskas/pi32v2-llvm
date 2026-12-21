; REQUIRES: pi32v2-registered-target
; RUN: opt -mtriple=pi32v2 -mcpu=r3 -passes='cgscc(inline)' -S < %s | FileCheck %s

; Optimizing for speed, a helper of 32 instructions is inlined where
; the call is in a loop, and otherwise called; so is one with a loop of its own.

define i32 @helper(i32 %x) {
  %v0 = mul i32 %x, 11
  %v1 = xor i32 %v0, 18
  %v2 = mul i32 %v1, 25
  %v3 = xor i32 %v2, 32
  %v4 = mul i32 %v3, 39
  %v5 = xor i32 %v4, 46
  %v6 = mul i32 %v5, 53
  %v7 = xor i32 %v6, 60
  %v8 = mul i32 %v7, 67
  %v9 = xor i32 %v8, 74
  %v10 = mul i32 %v9, 81
  %v11 = xor i32 %v10, 88
  %v12 = mul i32 %v11, 95
  %v13 = xor i32 %v12, 102
  %v14 = mul i32 %v13, 109
  %v15 = xor i32 %v14, 116
  %v16 = mul i32 %v15, 123
  %v17 = xor i32 %v16, 130
  %v18 = mul i32 %v17, 137
  %v19 = xor i32 %v18, 144
  %v20 = mul i32 %v19, 151
  %v21 = xor i32 %v20, 158
  %v22 = mul i32 %v21, 165
  %v23 = xor i32 %v22, 172
  %v24 = mul i32 %v23, 179
  %v25 = xor i32 %v24, 186
  %v26 = mul i32 %v25, 193
  %v27 = xor i32 %v26, 200
  %v28 = mul i32 %v27, 207
  %v29 = xor i32 %v28, 214
  %v30 = mul i32 %v29, 221
  %v31 = xor i32 %v30, 228
  ret i32 %v31
}

define i32 @loops(i32 %x) {
entry:
  br label %loop
loop:
  %s = phi i32 [ %x, %entry ], [ %v23, %loop ]
  %v0 = mul i32 %s, 11
  %v1 = xor i32 %v0, 18
  %v2 = mul i32 %v1, 25
  %v3 = xor i32 %v2, 32
  %v4 = mul i32 %v3, 39
  %v5 = xor i32 %v4, 46
  %v6 = mul i32 %v5, 53
  %v7 = xor i32 %v6, 60
  %v8 = mul i32 %v7, 67
  %v9 = xor i32 %v8, 74
  %v10 = mul i32 %v9, 81
  %v11 = xor i32 %v10, 88
  %v12 = mul i32 %v11, 95
  %v13 = xor i32 %v12, 102
  %v14 = mul i32 %v13, 109
  %v15 = xor i32 %v14, 116
  %v16 = mul i32 %v15, 123
  %v17 = xor i32 %v16, 130
  %v18 = mul i32 %v17, 137
  %v19 = xor i32 %v18, 144
  %v20 = mul i32 %v19, 151
  %v21 = xor i32 %v20, 158
  %v22 = mul i32 %v21, 165
  %v23 = xor i32 %v22, 172
  %c = icmp ult i32 %v23, 1000
  br i1 %c, label %loop, label %out
out:
  ret i32 %v23
}

; not in a loop
; CHECK-LABEL: @once(
; CHECK:       call i32 @helper(
; CHECK:       call i32 @loops(
define i32 @once(i32 %x) {
  %a = call i32 @helper(i32 %x)
  %b = call i32 @loops(i32 %a)
  ret i32 %b
}

; in a loop
; CHECK-LABEL: @many(
; CHECK-NOT:   call i32 @helper(
; CHECK:       call i32 @loops(
; CHECK-NOT:   call i32 @helper(
; CHECK:       ret i32
define i32 @many(i32 %x) {
entry:
  br label %loop
loop:
  %s = phi i32 [ %x, %entry ], [ %b, %loop ]
  %a = call i32 @helper(i32 %s)
  %b = call i32 @loops(i32 %a)
  %c = icmp ult i32 %b, 1000
  br i1 %c, label %loop, label %out
out:
  ret i32 %b
}

; the source asks for it
; CHECK-LABEL: @hinted(
; CHECK-NOT:   call i32 @helper(
; CHECK:       ret i32
define i32 @hinted(i32 %x) {
  %a = call i32 @helper(i32 %x) inlinehint
  ret i32 %a
}

; the only call of a function that then goes away
define linkonce_odr i32 @single(i32 %x) {
  %v0 = mul i32 %x, 13
  %v1 = xor i32 %v0, 20
  %v2 = mul i32 %v1, 27
  %v3 = xor i32 %v2, 34
  %v4 = mul i32 %v3, 41
  %v5 = xor i32 %v4, 48
  %v6 = mul i32 %v5, 55
  %v7 = xor i32 %v6, 62
  %v8 = mul i32 %v7, 69
  %v9 = xor i32 %v8, 76
  %v10 = mul i32 %v9, 83
  %v11 = xor i32 %v10, 90
  %v12 = mul i32 %v11, 97
  %v13 = xor i32 %v12, 104
  %v14 = mul i32 %v13, 111
  %v15 = xor i32 %v14, 118
  %v16 = mul i32 %v15, 125
  %v17 = xor i32 %v16, 132
  %v18 = mul i32 %v17, 139
  %v19 = xor i32 %v18, 146
  %v20 = mul i32 %v19, 153
  %v21 = xor i32 %v20, 160
  %v22 = mul i32 %v21, 167
  %v23 = xor i32 %v22, 174
  %v24 = mul i32 %v23, 181
  %v25 = xor i32 %v24, 188
  %v26 = mul i32 %v25, 195
  %v27 = xor i32 %v26, 202
  %v28 = mul i32 %v27, 209
  %v29 = xor i32 %v28, 216
  %v30 = mul i32 %v29, 223
  %v31 = xor i32 %v30, 230
  ret i32 %v31
}

; CHECK-LABEL: @wrapper(
; CHECK-NOT:   call i32 @single(
; CHECK:       ret i32
define i32 @wrapper(i32 %x) {
  %a = call i32 @single(i32 %x)
  ret i32 %a
}
