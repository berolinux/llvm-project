//===-- Implementation of getpwnam_r --------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "getpwnam_r.h"
#include "src/__support/common.h"
#include "src/__support/macros/config.h"
#include "src/__support/passwd_utils.h"

#include <errno.h>
#include <pwd.h>
#include <string.h>

namespace LIBC_NAMESPACE_DECL {

LLVM_LIBC_FUNCTION(int, getpwnam_r,
                   (const char *name, struct passwd *pwd, char *buf,
                    size_t buflen, struct passwd **result)) {
  *result = nullptr;
  // Use a temporary buffer for searching; then copy into user buffer.
  char *tmp_buf = nullptr;
  size_t tmp_size = 0;
  struct passwd tmp_pw;
  struct passwd *found = nullptr;

  int rv = passwd_utils::find_passwd(name, 0, &tmp_pw, &tmp_buf, &tmp_size,
                                     &found);
  if (rv != 0) {
    free(tmp_buf);
    return rv;
  }
  if (!found) {
    free(tmp_buf);
    return 0; // Not found, *result remains nullptr.
  }

  // Calculate the space needed.
  size_t name_len = strlen(tmp_pw.pw_name) + 1;
  size_t passwd_len = strlen(tmp_pw.pw_passwd) + 1;
  size_t gecos_len = strlen(tmp_pw.pw_gecos) + 1;
  size_t dir_len = strlen(tmp_pw.pw_dir) + 1;
  size_t shell_len = strlen(tmp_pw.pw_shell) + 1;
  size_t total = name_len + passwd_len + gecos_len + dir_len + shell_len;

  if (total > buflen) {
    free(tmp_buf);
    return ERANGE;
  }

  char *p = buf;
  pwd->pw_name = p;
  memcpy(p, tmp_pw.pw_name, name_len);
  p += name_len;
  pwd->pw_passwd = p;
  memcpy(p, tmp_pw.pw_passwd, passwd_len);
  p += passwd_len;
  pwd->pw_uid = tmp_pw.pw_uid;
  pwd->pw_gid = tmp_pw.pw_gid;
  pwd->pw_gecos = p;
  memcpy(p, tmp_pw.pw_gecos, gecos_len);
  p += gecos_len;
  pwd->pw_dir = p;
  memcpy(p, tmp_pw.pw_dir, dir_len);
  p += dir_len;
  pwd->pw_shell = p;
  memcpy(p, tmp_pw.pw_shell, shell_len);

  *result = pwd;
  free(tmp_buf);
  return 0;
}

} // namespace LIBC_NAMESPACE_DECL