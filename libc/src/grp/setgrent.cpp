//===-- Implementation of setgrent ----------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "setgrent.h"
#include "src/__support/common.h"
#include "src/__support/macros/config.h"

#include <grp.h>

namespace LIBC_NAMESPACE_DECL {

extern void __llvm_libc_setgrent();

LLVM_LIBC_FUNCTION(void, setgrent, ()) { __llvm_libc_setgrent(); }

} // namespace LIBC_NAMESPACE_DECL