//===-- Implementation header of wordexp -------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC_WORDEXP_WORDEXP_H
#define LLVM_LIBC_SRC_WORDEXP_WORDEXP_H

#include "src/__support/macros/config.h"
#include <wordexp.h>

namespace LIBC_NAMESPACE_DECL {

int wordexp(const char *__restrict words, wordexp_t *__restrict pwordexp,
            int flags);

} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC_WORDEXP_WORDEXP_H