//===-- Implementation of dlclose -----------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "dlclose.h"

#include "src/__support/common.h"
#include "src/__support/macros/config.h"

extern "C" {
int __rtld_dlclose(void *handle) __attribute__((weak));
}

namespace LIBC_NAMESPACE_DECL {

LLVM_LIBC_FUNCTION(int, dlclose, (void *handle)) {
  if (__rtld_dlclose)
    return __rtld_dlclose(handle);
  return -1;
}

} // namespace LIBC_NAMESPACE_DECL
