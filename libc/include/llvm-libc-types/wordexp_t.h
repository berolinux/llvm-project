//===-- Definition of wordexp_t -------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_TYPES_WORDEXP_T_H
#define LLVM_LIBC_TYPES_WORDEXP_T_H

#include "llvm-libc-types/size_t.h"

typedef struct {
  size_t we_wordc;
  char **we_wordv;
  size_t we_offs;
} wordexp_t;

#endif // LLVM_LIBC_TYPES_WORDEXP_T_H