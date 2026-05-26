//===-- Implementation of setpwent ----------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "setpwent.h"
#include "src/__support/common.h"
#include "src/__support/macros/config.h"

#include <pwd.h>

namespace LIBC_NAMESPACE_DECL {

// Defined in getpwent.cpp.
extern void __llvm_libc_setpwent();

LLVM_LIBC_FUNCTION(void, setpwent, ()) { __llvm_libc_setpwent(); }

} // namespace LIBC_NAMESPACE_DECL