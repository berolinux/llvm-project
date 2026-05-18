//===-- Implementation of delerror ----------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "dlerror.h"

#include "src/__support/common.h"
#include "src/__support/macros/config.h"

namespace LIBC_NAMESPACE_DECL {

extern "C" {
char *__rtld_dlerror(void) __attribute__((weak));
}

LLVM_LIBC_FUNCTION(char *, dlerror, ()) {
  if (__rtld_dlerror)
    return __rtld_dlerror();
  return const_cast<char *>("dynamic loading not supported");
}

} // namespace LIBC_NAMESPACE_DECL
