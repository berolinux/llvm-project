//===-- Implementation of getpwent ----------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "getpwent.h"
#include "src/__support/common.h"
#include "src/__support/macros/config.h"
#include "src/__support/passwd_utils.h"

#include <fcntl.h>
#include <pwd.h>
#include <unistd.h>

namespace LIBC_NAMESPACE_DECL {

static passwd_utils::PwEntState pw_state;

LLVM_LIBC_FUNCTION(struct passwd *, getpwent, ()) {
  if (pw_state.fd < 0) {
    pw_state.fd = open("/etc/passwd", O_RDONLY | O_CLOEXEC);
    if (pw_state.fd < 0)
      return nullptr;
    pw_state.buf_used = 0;
  }

  while (passwd_utils::read_line(pw_state.fd, &pw_state.buf,
                                 &pw_state.buf_size,
                                 &pw_state.buf_used) >= 0) {
    if (passwd_utils::parse_passwd_line(pw_state.buf, &pw_state.pw))
      return &pw_state.pw;
  }
  return nullptr;
}

// These are declared in separate files but share the same state.
void __llvm_libc_setpwent() {
  if (pw_state.fd >= 0) {
    close(pw_state.fd);
    pw_state.fd = -1;
    pw_state.buf_used = 0;
  }
}

void __llvm_libc_endpwent() { __llvm_libc_setpwent(); }

} // namespace LIBC_NAMESPACE_DECL