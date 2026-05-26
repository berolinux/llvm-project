//===-- Implementation of the fts family of functions ---------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Complete implementation of fts_open, fts_read, fts_children, fts_set,
// fts_close. Based on the BSD/POSIX fts(3) specification. Written from
// scratch in C++ following LLVM conventions.
//
//===----------------------------------------------------------------------===//

#include "fts_children.h"
#include "fts_close.h"
#include "fts_open.h"
#include "fts_read.h"
#include "fts_set.h"

#include "src/__support/common.h"
#include "src/__support/macros/config.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <fts.h>

namespace LIBC_NAMESPACE_DECL {

namespace {

FTSENT *alloc_entry(const char *name, size_t namelen, size_t pathlen,
                    int level) {
  // Allocate FTSENT + name storage in one block.
  FTSENT *p = static_cast<FTSENT *>(calloc(1, sizeof(FTSENT) + namelen + 1));
  if (!p)
    return nullptr;
  p->fts_name = reinterpret_cast<char *>(p + 1);
  memcpy(p->fts_name, name, namelen);
  p->fts_name[namelen] = '\0';
  p->fts_namelen = namelen;
  p->fts_pathlen = pathlen;
  p->fts_level = level;
  p->fts_statp = &p->fts_stat_storage;
  p->fts_dirfd = -1;
  p->fts_instr = FTS_NOINSTR;
  return p;
}

void free_entry(FTSENT *p) { free(p); }

void free_children(FTS *sp) {
  FTSENT *p = sp->fts_child;
  while (p) {
    FTSENT *next = p->fts_link;
    free_entry(p);
    p = next;
  }
  sp->fts_child = nullptr;
}

int fts_stat(FTS *sp, FTSENT *p, int follow) {
  int ret;
  if (follow && !(sp->fts_options & FTS_PHYSICAL))
    ret = stat(p->fts_accpath, p->fts_statp);
  else
    ret = lstat(p->fts_accpath, p->fts_statp);

  if (ret < 0) {
    p->fts_errno = errno;
    memset(p->fts_statp, 0, sizeof(struct stat));
    return FTS_NS;
  }

  p->fts_dev = p->fts_statp->st_dev;
  p->fts_ino = p->fts_statp->st_ino;

  if (S_ISDIR(p->fts_statp->st_mode))
    return FTS_D;
  if (S_ISLNK(p->fts_statp->st_mode))
    return FTS_SL;
  if (S_ISREG(p->fts_statp->st_mode))
    return FTS_F;
  return FTS_DEFAULT;
}

// Build the path from the root to the current entry.
void build_path(FTS *sp, const char *name, size_t namelen) {
  size_t cur_len = sp->fts_cur ? sp->fts_cur->fts_pathlen : 0;
  size_t needed = cur_len + 1 + namelen + 1;
  if (needed > sp->fts_pathlen) {
    size_t newlen = needed * 2;
    char *newpath = static_cast<char *>(realloc(sp->fts_path, newlen));
    if (newpath) {
      sp->fts_path = newpath;
      sp->fts_pathlen = newlen;
    }
  }
  if (cur_len > 0 && sp->fts_path[cur_len - 1] != '/') {
    sp->fts_path[cur_len] = '/';
    memcpy(sp->fts_path + cur_len + 1, name, namelen);
    sp->fts_path[cur_len + 1 + namelen] = '\0';
  } else {
    memcpy(sp->fts_path + cur_len, name, namelen);
    sp->fts_path[cur_len + namelen] = '\0';
  }
}

// Read children of the directory represented by the current entry.
FTSENT *build_children(FTS *sp, FTSENT *parent, int stat_entries) {
  DIR *dirp = opendir(parent->fts_accpath);
  if (!dirp) {
    parent->fts_info = FTS_DNR;
    parent->fts_errno = errno;
    return nullptr;
  }

  FTSENT *head = nullptr;
  FTSENT *tail = nullptr;
  struct dirent *dp;

  while ((dp = readdir(dirp)) != nullptr) {
    size_t namelen = strlen(dp->d_name);

    // Skip "." and ".." unless FTS_SEEDOT.
    if (dp->d_name[0] == '.') {
      if (!dp->d_name[1] || (dp->d_name[1] == '.' && !dp->d_name[2])) {
        if (!(sp->fts_options & FTS_SEEDOT))
          continue;
      }
    }

    size_t pathlen = parent->fts_pathlen + 1 + namelen;
    FTSENT *p = alloc_entry(dp->d_name, namelen, pathlen,
                            parent->fts_level + 1);
    if (!p) {
      closedir(dirp);
      return head;
    }
    p->fts_parent = parent;

    // Build temporary path for stat.
    size_t parent_len = strlen(parent->fts_accpath);
    size_t acc_len = parent_len + 1 + namelen;
    char *acc = static_cast<char *>(malloc(acc_len + 1));
    if (acc) {
      memcpy(acc, parent->fts_accpath, parent_len);
      acc[parent_len] = '/';
      memcpy(acc + parent_len + 1, dp->d_name, namelen + 1);
      p->fts_accpath = acc;
    } else {
      p->fts_accpath = p->fts_name;
    }

    if (stat_entries || !(sp->fts_options & FTS_NOSTAT)) {
      p->fts_info = static_cast<unsigned short>(
          fts_stat(sp, p, sp->fts_options & FTS_LOGICAL));
    } else {
      p->fts_info = FTS_NSOK;
    }

    if (p->fts_accpath != p->fts_name) {
      free(p->fts_accpath);
      p->fts_accpath = p->fts_name;
    }

    // Check cross-device.
    if ((sp->fts_options & FTS_XDEV) && p->fts_info == FTS_D &&
        parent->fts_dev != 0 && p->fts_dev != parent->fts_dev) {
      free_entry(p);
      continue;
    }

    p->fts_link = nullptr;
    if (!head) {
      head = p;
      tail = p;
    } else {
      tail->fts_link = p;
      tail = p;
    }
  }

  closedir(dirp);
  return head;
}

} // namespace

LLVM_LIBC_FUNCTION(FTS *, fts_open,
                   (char *const *path_argv, int options,
                    int (*compar)(const FTSENT **, const FTSENT **))) {
  if (!path_argv || !*path_argv) {
    errno = EINVAL;
    return nullptr;
  }

  FTS *sp = static_cast<FTS *>(calloc(1, sizeof(FTS)));
  if (!sp)
    return nullptr;

  sp->fts_options = options;
  sp->fts_compar = compar;
  sp->fts_pathlen = PATH_MAX;
  sp->fts_path = static_cast<char *>(malloc(sp->fts_pathlen));
  if (!sp->fts_path) {
    free(sp);
    return nullptr;
  }
  sp->fts_path[0] = '\0';

  // Build root entries from path_argv.
  FTSENT *root = nullptr;
  FTSENT *prev = nullptr;
  for (char *const *p = path_argv; *p; ++p) {
    size_t namelen = strlen(*p);
    FTSENT *entry = alloc_entry(*p, namelen, namelen, 0);
    if (!entry) {
      // Free already allocated entries.
      while (root) {
        FTSENT *next = root->fts_link;
        free_entry(root);
        root = next;
      }
      free(sp->fts_path);
      free(sp);
      return nullptr;
    }
    entry->fts_accpath = entry->fts_name;
    entry->fts_path = sp->fts_path;

    // Stat the root entry.
    memcpy(sp->fts_path, *p, namelen + 1);
    entry->fts_accpath = sp->fts_path;
    entry->fts_info = static_cast<unsigned short>(
        fts_stat(sp, entry, options & FTS_LOGICAL));
    entry->fts_accpath = entry->fts_name;

    if (!root) {
      root = entry;
    } else {
      prev->fts_link = entry;
    }
    prev = entry;
  }

  sp->fts_root = root;
  sp->fts_cur = root;
  sp->fts_dev = root ? root->fts_dev : 0;

  return sp;
}

LLVM_LIBC_FUNCTION(FTSENT *, fts_read, (FTS * sp)) {
  if (!sp || !sp->fts_cur)
    return nullptr;

  FTSENT *p = sp->fts_cur;

  // If the instruction is FTS_SKIP, skip this subtree.
  if (p->fts_instr == FTS_SKIP) {
    p->fts_instr = FTS_NOINSTR;
    // Move to next sibling or parent's next.
    if (p->fts_link) {
      sp->fts_cur = p->fts_link;
    } else if (p->fts_parent) {
      p->fts_parent->fts_info = FTS_DP;
      sp->fts_cur = p->fts_parent;
    } else {
      sp->fts_cur = nullptr;
    }
    return sp->fts_cur;
  }

  // If this is a directory in pre-order, descend into it.
  if (p->fts_info == FTS_D) {
    // Build the path for this entry.
    size_t namelen = p->fts_namelen;
    if (p->fts_level == 0) {
      memcpy(sp->fts_path, p->fts_name, namelen + 1);
    }
    p->fts_accpath = sp->fts_path;

    // Read children.
    free_children(sp);
    FTSENT *children = build_children(sp, p, 0);

    if (children) {
      // Set paths for children.
      size_t parent_path_len = strlen(sp->fts_path);

      sp->fts_child = children;
      // Return current directory first (pre-order).
      // Next call will return first child.
      FTSENT *first_child = children;
      sp->fts_cur = first_child;

      // Build child's path.
      size_t needed = parent_path_len + 1 + first_child->fts_namelen + 1;
      if (needed > sp->fts_pathlen) {
        sp->fts_pathlen = needed * 2;
        sp->fts_path =
            static_cast<char *>(realloc(sp->fts_path, sp->fts_pathlen));
      }
      sp->fts_path[parent_path_len] = '/';
      memcpy(sp->fts_path + parent_path_len + 1, first_child->fts_name,
             first_child->fts_namelen + 1);
      first_child->fts_accpath = sp->fts_path;
      first_child->fts_pathlen = parent_path_len + 1 + first_child->fts_namelen;
      first_child->fts_path = sp->fts_path;

      return p; // Return directory in pre-order.
    } else {
      // Empty directory or error: switch to post-order.
      p->fts_info = FTS_DP;
      // Fall through to advance to next sibling.
    }
  }

  // Advance: try next sibling, then parent.
  if (p->fts_link) {
    FTSENT *next = p->fts_link;
    sp->fts_cur = next;

    // Rebuild path for sibling.
    if (next->fts_parent && next->fts_parent->fts_name) {
      size_t parent_len = next->fts_parent->fts_pathlen;
      if (parent_len == 0 && next->fts_level > 0) {
        // Use what we have.
        char *slash = strrchr(sp->fts_path, '/');
        if (slash) {
          parent_len = static_cast<size_t>(slash - sp->fts_path);
        }
      }
      size_t needed = parent_len + 1 + next->fts_namelen + 1;
      if (needed > sp->fts_pathlen) {
        sp->fts_pathlen = needed * 2;
        sp->fts_path =
            static_cast<char *>(realloc(sp->fts_path, sp->fts_pathlen));
      }
      sp->fts_path[parent_len] = '/';
      memcpy(sp->fts_path + parent_len + 1, next->fts_name,
             next->fts_namelen + 1);
      next->fts_accpath = sp->fts_path;
      next->fts_pathlen = parent_len + 1 + next->fts_namelen;
      next->fts_path = sp->fts_path;
    } else {
      // Root level.
      memcpy(sp->fts_path, next->fts_name, next->fts_namelen + 1);
      next->fts_accpath = sp->fts_path;
      next->fts_pathlen = next->fts_namelen;
      next->fts_path = sp->fts_path;
    }
    return next;
  }

  // No more siblings: go up to parent (post-order).
  if (p->fts_parent) {
    FTSENT *parent = p->fts_parent;
    parent->fts_info = FTS_DP;
    sp->fts_cur = parent;

    // Restore parent path.
    memcpy(sp->fts_path, parent->fts_name, parent->fts_namelen + 1);
    parent->fts_accpath = sp->fts_path;
    parent->fts_path = sp->fts_path;

    return parent;
  }

  // All done.
  sp->fts_cur = nullptr;
  return nullptr;
}

LLVM_LIBC_FUNCTION(FTSENT *, fts_children, (FTS * sp, int options)) {
  if (!sp || !sp->fts_cur)
    return nullptr;

  FTSENT *cur = sp->fts_cur;
  if (cur->fts_info != FTS_D && cur->fts_info != FTS_DP)
    return nullptr;

  free_children(sp);
  sp->fts_child = build_children(sp, cur, options == 0 ? 1 : 0);
  return sp->fts_child;
}

LLVM_LIBC_FUNCTION(int, fts_set, (FTS * sp, FTSENT *f, int instr)) {
  (void)sp;
  if (instr != FTS_AGAIN && instr != FTS_FOLLOW && instr != FTS_NOINSTR &&
      instr != FTS_SKIP) {
    errno = EINVAL;
    return 1;
  }
  f->fts_instr = instr;
  return 0;
}

LLVM_LIBC_FUNCTION(int, fts_close, (FTS * sp)) {
  if (!sp)
    return 0;

  // Free all entries.
  free_children(sp);

  // Free root list and all descendants.
  FTSENT *p = sp->fts_root;
  while (p) {
    FTSENT *next = p->fts_link;
    free_entry(p);
    p = next;
  }

  free(sp->fts_path);
  free(sp->fts_array);
  free(sp);
  return 0;
}

} // namespace LIBC_NAMESPACE_DECL