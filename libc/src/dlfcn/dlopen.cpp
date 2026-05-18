//===-- Implementation of dlopen -----------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "dlopen.h"

#include "src/__support/common.h"
#include "src/__support/macros/config.h"

// When the shared library / dynamic linker is enabled, delegate to the
// runtime loader. Otherwise, return stub values.
extern "C" {
void *__rtld_dlopen(const char *filename, int flags)
    __attribute__((weak));
}

namespace LIBC_NAMESPACE_DECL {

LLVM_LIBC_FUNCTION(void *, dlopen, (const char *filename, int flags)) {
  if (__rtld_dlopen)
    return __rtld_dlopen(filename, flags);
  return nullptr;
}

} // namespace LIBC_NAMESPACE_DECL
