//===-- Definition of struct passwd ----------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_TYPES_STRUCT_PASSWD_H
#define LLVM_LIBC_TYPES_STRUCT_PASSWD_H

#include "llvm-libc-types/gid_t.h"
#include "llvm-libc-types/uid_t.h"

struct passwd {
  char *pw_name;
  char *pw_passwd;
  uid_t pw_uid;
  gid_t pw_gid;
  char *pw_gecos;
  char *pw_dir;
  char *pw_shell;
};

#endif // LLVM_LIBC_TYPES_STRUCT_PASSWD_H