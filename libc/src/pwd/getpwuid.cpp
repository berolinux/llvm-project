//===-- Implementation of getpwuid ----------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "getpwuid.h"
#include "src/__support/common.h"
#include "src/__support/macros/config.h"
#include "src/__support/passwd_utils.h"

#include <pwd.h>

namespace LIBC_NAMESPACE_DECL {

LLVM_LIBC_FUNCTION(struct passwd *, getpwuid, (uid_t uid)) {
  static struct passwd pw;
  static char *buf = nullptr;
  static size_t buf_size = 0;
  struct passwd *result = nullptr;

  passwd_utils::find_passwd(nullptr, uid, &pw, &buf, &buf_size, &result);
  return result;
}

} // namespace LIBC_NAMESPACE_DECL