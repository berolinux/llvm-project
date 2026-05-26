//===-- Definition of FTS and FTSENT types --------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_TYPES_FTS_H
#define LLVM_LIBC_TYPES_FTS_H

#include "llvm-libc-types/dev_t.h"
#include "llvm-libc-types/ino_t.h"
#include "llvm-libc-types/size_t.h"

#include <sys/stat.h>
#include <sys/types.h>

// fts_open options.
#define FTS_COMFOLLOW 0x0001
#define FTS_LOGICAL 0x0002
#define FTS_NOCHDIR 0x0004
#define FTS_NOSTAT 0x0008
#define FTS_PHYSICAL 0x0010
#define FTS_SEEDOT 0x0020
#define FTS_XDEV 0x0040

// fts_info values.
#define FTS_D 1
#define FTS_DC 2
#define FTS_DEFAULT 3
#define FTS_DNR 4
#define FTS_DOT 5
#define FTS_DP 6
#define FTS_ERR 7
#define FTS_F 8
#define FTS_NS 10
#define FTS_NSOK 11
#define FTS_SL 12
#define FTS_SLNONE 13

// fts_set instructions.
#define FTS_AGAIN 1
#define FTS_FOLLOW 2
#define FTS_NOINSTR 3
#define FTS_SKIP 4

typedef struct _ftsent {
  unsigned short fts_info;
  char *fts_accpath;
  char *fts_path;
  size_t fts_pathlen;
  char *fts_name;
  size_t fts_namelen;
  int fts_level;
  int fts_errno;
  long long fts_number;
  void *fts_pointer;
  struct _ftsent *fts_parent;
  struct _ftsent *fts_link;
  struct _ftsent *fts_cycle;
  struct stat *fts_statp;
  // Internal fields.
  struct stat fts_stat_storage;
  dev_t fts_dev;
  ino_t fts_ino;
  int fts_instr;
  int fts_dirfd;
} FTSENT;

typedef struct {
  FTSENT *fts_cur;
  FTSENT *fts_child;
  FTSENT **fts_array;
  int fts_options;
  int (*fts_compar)(const FTSENT **, const FTSENT **);
  // Internal fields.
  char *fts_path;
  size_t fts_pathlen;
  FTSENT *fts_root;
  dev_t fts_dev;
  int fts_nitems;
} FTS;

#endif // LLVM_LIBC_TYPES_FTS_H