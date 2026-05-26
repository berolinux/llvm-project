//===-- Implementation of getgrent ----------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "getgrent.h"
#include "src/__support/common.h"
#include "src/__support/macros/config.h"
#include "src/__support/passwd_utils.h"

#include <fcntl.h>
#include <grp.h>
#include <unistd.h>

namespace LIBC_NAMESPACE_DECL {

static passwd_utils::GrEntState gr_state;

LLVM_LIBC_FUNCTION(struct group *, getgrent, ()) {
  if (gr_state.fd < 0) {
    gr_state.fd = open("/etc/group", O_RDONLY | O_CLOEXEC);
    if (gr_state.fd < 0)
      return nullptr;
    gr_state.buf_used = 0;
  }

  while (passwd_utils::read_line(gr_state.fd, &gr_state.buf,
                                 &gr_state.buf_size,
                                 &gr_state.buf_used) >= 0) {
    if (passwd_utils::parse_group_line(gr_state.buf, &gr_state.gr,
                                       &gr_state.members,
                                       &gr_state.members_cap))
      return &gr_state.gr;
  }
  return nullptr;
}

void __llvm_libc_setgrent() {
  if (gr_state.fd >= 0) {
    close(gr_state.fd);
    gr_state.fd = -1;
    gr_state.buf_used = 0;
  }
}

void __llvm_libc_endgrent() { __llvm_libc_setgrent(); }

} // namespace LIBC_NAMESPACE_DECL