//===-- Implementation of endpwent ----------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "endpwent.h"
#include "src/__support/common.h"
#include "src/__support/macros/config.h"

#include <pwd.h>

namespace LIBC_NAMESPACE_DECL {

// Defined in getpwent.cpp.
extern void __llvm_libc_endpwent();

LLVM_LIBC_FUNCTION(void, endpwent, ()) { __llvm_libc_endpwent(); }

} // namespace LIBC_NAMESPACE_DECL