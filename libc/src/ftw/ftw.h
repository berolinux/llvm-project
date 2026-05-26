//===-- Implementation header of ftw -----------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC_FTW_FTW_H
#define LLVM_LIBC_SRC_FTW_FTW_H

#include "src/__support/macros/config.h"
#include <ftw.h>
#include <sys/stat.h>

namespace LIBC_NAMESPACE_DECL {

int ftw(const char *dirpath,
        int (*fn)(const char *, const struct stat *, int), int nopenfd);

} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC_FTW_FTW_H