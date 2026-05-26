//===-- Definition of struct utmpx ----------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_TYPES_STRUCT_UTMPX_H
#define LLVM_LIBC_TYPES_STRUCT_UTMPX_H

#include "llvm-libc-types/pid_t.h"
#include "llvm-libc-types/struct_timeval.h"

#define EMPTY 0
#define RUN_LVL 1
#define BOOT_TIME 2
#define NEW_TIME 3
#define OLD_TIME 4
#define INIT_PROCESS 5
#define LOGIN_PROCESS 6
#define USER_PROCESS 7
#define DEAD_PROCESS 8

struct utmpx {
  short ut_type;
  pid_t ut_pid;
  char ut_line[32];
  char ut_id[4];
  char ut_user[32];
  char ut_host[256];
  struct {
    short e_termination;
    short e_exit;
  } ut_exit;
  int ut_session;
  struct timeval ut_tv;
  unsigned int ut_addr_v6[4];
  char __unused[20];
};

#endif // LLVM_LIBC_TYPES_STRUCT_UTMPX_H