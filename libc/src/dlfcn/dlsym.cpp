//===-- Implementation of dlsym ------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "dlsym.h"

#include "src/__support/common.h"
#include "src/__support/macros/config.h"

extern "C" {
void *__rtld_dlsym(void *handle, const char *symbol)
    __attribute__((weak));
}

namespace LIBC_NAMESPACE_DECL {

LLVM_LIBC_FUNCTION(void *, dlsym,
                   (void *__restrict handle, const char *__restrict symbol)) {
  if (__rtld_dlsym)
    return __rtld_dlsym(handle, symbol);
  return nullptr;
}

} // namespace LIBC_NAMESPACE_DECL
