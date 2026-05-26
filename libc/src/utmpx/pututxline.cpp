//===-- Implementation of pututxline (stub) --------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "pututxline.h"
#include "src/__support/common.h"
#include "src/__support/macros/config.h"

#include <utmpx.h>

namespace LIBC_NAMESPACE_DECL {

LLVM_LIBC_FUNCTION(struct utmpx *, pututxline, (const struct utmpx *ut)) {
  (void)ut;
  return nullptr;
}

} // namespace LIBC_NAMESPACE_DECL