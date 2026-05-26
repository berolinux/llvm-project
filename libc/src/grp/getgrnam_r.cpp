//===-- Implementation of getgrnam_r --------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "getgrnam_r.h"
#include "src/__support/common.h"
#include "src/__support/macros/config.h"
#include "src/__support/passwd_utils.h"

#include <errno.h>
#include <grp.h>
#include <string.h>

namespace LIBC_NAMESPACE_DECL {

LLVM_LIBC_FUNCTION(int, getgrnam_r,
                   (const char *name, struct group *grp, char *buf,
                    size_t buflen, struct group **result)) {
  *result = nullptr;
  char *tmp_buf = nullptr;
  size_t tmp_size = 0;
  char **tmp_members = nullptr;
  size_t tmp_members_cap = 0;
  struct group tmp_gr;
  struct group *found = nullptr;

  int rv = passwd_utils::find_group(name, 0, &tmp_gr, &tmp_buf, &tmp_size,
                                    &tmp_members, &tmp_members_cap, &found);
  if (rv != 0) {
    free(tmp_buf);
    free(tmp_members);
    return rv;
  }
  if (!found) {
    free(tmp_buf);
    free(tmp_members);
    return 0;
  }

  // Count members and calculate space needed.
  size_t nmem = 0;
  size_t strings_len = 0;
  strings_len += strlen(tmp_gr.gr_name) + 1;
  strings_len += strlen(tmp_gr.gr_passwd) + 1;
  for (size_t i = 0; tmp_gr.gr_mem[i]; ++i) {
    strings_len += strlen(tmp_gr.gr_mem[i]) + 1;
    ++nmem;
  }

  // Need space for: (nmem+1) pointers + strings, aligned.
  size_t ptrs_size = (nmem + 1) * sizeof(char *);
  // Align pointer array.
  size_t align_pad = (sizeof(char *) - (reinterpret_cast<uintptr_t>(buf) %
                                        sizeof(char *))) %
                     sizeof(char *);
  size_t total = align_pad + ptrs_size + strings_len;

  if (total > buflen) {
    free(tmp_buf);
    free(tmp_members);
    return ERANGE;
  }

  char *p = buf + align_pad;
  grp->gr_mem = reinterpret_cast<char **>(p);
  p += ptrs_size;

  grp->gr_name = p;
  size_t len = strlen(tmp_gr.gr_name) + 1;
  memcpy(p, tmp_gr.gr_name, len);
  p += len;

  grp->gr_passwd = p;
  len = strlen(tmp_gr.gr_passwd) + 1;
  memcpy(p, tmp_gr.gr_passwd, len);
  p += len;

  grp->gr_gid = tmp_gr.gr_gid;

  for (size_t i = 0; i < nmem; ++i) {
    grp->gr_mem[i] = p;
    len = strlen(tmp_gr.gr_mem[i]) + 1;
    memcpy(p, tmp_gr.gr_mem[i], len);
    p += len;
  }
  grp->gr_mem[nmem] = nullptr;

  *result = grp;
  free(tmp_buf);
  free(tmp_members);
  return 0;
}

} // namespace LIBC_NAMESPACE_DECL