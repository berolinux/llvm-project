//===-- Implementation of getgrnam ----------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "getgrnam.h"
#include "src/__support/common.h"
#include "src/__support/macros/config.h"
#include "src/__support/passwd_utils.h"

#include <grp.h>

namespace LIBC_NAMESPACE_DECL {

LLVM_LIBC_FUNCTION(struct group *, getgrnam, (const char *name)) {
  static struct group gr;
  static char *buf = nullptr;
  static size_t buf_size = 0;
  static char **members = nullptr;
  static size_t members_cap = 0;
  struct group *result = nullptr;

  passwd_utils::find_group(name, 0, &gr, &buf, &buf_size, &members,
                           &members_cap, &result);
  return result;
}

} // namespace LIBC_NAMESPACE_DECL