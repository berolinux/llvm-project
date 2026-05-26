//===-- Implementation of nftw --------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// File tree walk implementation. Inspired by musl's nftw.c, rewritten in
// C++ style with LLVM conventions.
//
//===----------------------------------------------------------------------===//

#include "nftw.h"
#include "src/__support/common.h"
#include "src/__support/macros/config.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

namespace LIBC_NAMESPACE_DECL {

namespace {

// History node for cycle detection.
struct HistoryNode {
  HistoryNode *chain;
  dev_t dev;
  ino_t ino;
  int level;
  int base;
};

int do_nftw(char *path,
            int (*fn)(const char *, const struct stat *, int, struct FTW *),
            int fd_limit, int flags, HistoryNode *history) {
  size_t path_len = strlen(path);
  // Strip trailing slash for consistency (except root "/").
  size_t j = (path_len > 0 && path[path_len - 1] == '/') ? path_len - 1
                                                          : path_len;

  struct stat st;
  st.st_dev = 0;
  st.st_ino = 0;
  int type;

  if ((flags & FTW_PHYS) ? lstat(path, &st) : stat(path, &st) < 0) {
    if (!(flags & FTW_PHYS) && errno == ENOENT && !lstat(path, &st))
      type = FTW_SLN;
    else if (errno != EACCES)
      return -1;
    else
      type = FTW_NS;
  } else if (S_ISDIR(st.st_mode)) {
    type = (flags & FTW_DEPTH) ? FTW_DP : FTW_D;
  } else if (S_ISLNK(st.st_mode)) {
    type = (flags & FTW_PHYS) ? FTW_SL : FTW_SLN;
  } else {
    type = FTW_F;
  }

  // If FTW_MOUNT, skip entries on different filesystems.
  if ((flags & FTW_MOUNT) && history && type != FTW_NS &&
      st.st_dev != history->dev)
    return 0;

  HistoryNode current;
  current.chain = history;
  current.dev = st.st_dev;
  current.ino = st.st_ino;
  current.level = history ? history->level + 1 : 0;
  current.base = static_cast<int>(j + 1);

  struct FTW lev;
  lev.level = current.level;
  if (history) {
    lev.base = history->base;
  } else {
    size_t k = j;
    while (k > 0 && path[k] == '/')
      --k;
    while (k > 0 && path[k - 1] != '/')
      --k;
    lev.base = static_cast<int>(k);
  }

  int dfd = -1;
  int err = 0;
  if (type == FTW_D || type == FTW_DP) {
    dfd = open(path, O_RDONLY | O_CLOEXEC);
    err = errno;
    if (dfd < 0 && err == EACCES)
      type = FTW_DNR;
    if (!fd_limit && dfd >= 0)
      close(dfd);
  }

  // Pre-order callback (unless FTW_DEPTH).
  int r;
  if (!(flags & FTW_DEPTH)) {
    r = fn(path, &st, type, &lev);
    if (r)
      return r;
  }

  // Cycle detection.
  for (HistoryNode *h = history; h; h = h->chain) {
    if (h->dev == st.st_dev && h->ino == st.st_ino)
      return 0;
  }

  // Recurse into directories.
  if ((type == FTW_D || type == FTW_DP) && fd_limit) {
    if (dfd < 0) {
      errno = err;
      return -1;
    }
    DIR *d = fdopendir(dfd);
    if (d) {
      struct dirent *de;
      while ((de = readdir(d))) {
        // Skip "." and "..".
        if (de->d_name[0] == '.' &&
            (!de->d_name[1] ||
             (de->d_name[1] == '.' && !de->d_name[2])))
          continue;

        if (strlen(de->d_name) >= PATH_MAX - path_len) {
          errno = ENAMETOOLONG;
          closedir(d);
          return -1;
        }
        path[j] = '/';
        strcpy(path + j + 1, de->d_name);
        r = do_nftw(path, fn, fd_limit - 1, flags, &current);
        if (r) {
          closedir(d);
          return r;
        }
      }
      closedir(d);
    } else {
      close(dfd);
      return -1;
    }
  }

  // Restore the original path.
  path[path_len] = '\0';

  // Post-order callback (with FTW_DEPTH).
  if (flags & FTW_DEPTH) {
    r = fn(path, &st, type, &lev);
    if (r)
      return r;
  }

  return 0;
}

} // namespace

LLVM_LIBC_FUNCTION(int, nftw,
                   (const char *dirpath,
                    int (*fn)(const char *, const struct stat *, int,
                              struct FTW *),
                    int nopenfd, int flags)) {
  if (nopenfd <= 0)
    return 0;

  size_t len = strlen(dirpath);
  if (len > PATH_MAX) {
    errno = ENAMETOOLONG;
    return -1;
  }

  char pathbuf[PATH_MAX + 1];
  memcpy(pathbuf, dirpath, len + 1);
  return do_nftw(pathbuf, fn, nopenfd, flags, nullptr);
}

} // namespace LIBC_NAMESPACE_DECL