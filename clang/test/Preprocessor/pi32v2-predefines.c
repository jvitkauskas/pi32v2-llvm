// RUN: %clang_cc1 -triple pi32v2 -E -dM %s | FileCheck %s --check-prefixes=CHECK,C
// RUN: %clang_cc1 -triple pi32v2 -x c++ -E -dM %s | FileCheck %s --check-prefixes=CXX,CHECK

// C-NOT: _GNU_SOURCE
// CXX: #define _GNU_SOURCE 1
// CHECK: #define __PI32V2__ 1
