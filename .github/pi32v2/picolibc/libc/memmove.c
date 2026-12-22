// picolibc's own memmove, a word at a time: the library is built for size, which would make it a byte loop.
//
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#undef __OPTIMIZE_SIZE__
#include "../../string/memmove.c"
