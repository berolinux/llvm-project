//===-- Implementation of ftw ---------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// ftw() is implemented as a thin wrapper around nftw() with physical walk
// and no extra flags, adapting the simpler 3-argument callback to the
// nftw 4-argument callback signature.
//
//===----------------------------------------------------------------------===//

#include "ftw.h"
#include "src/__support/common.h"
#include "src/__support/macros/config.h"

#include <errno.h>
#include <ftw.h>
#include <limits.h>
#include <string.h>
#include <sys/stat.h>

// We reuse the nftw implementation from this same directory.
// ftw() effectively calls nftw() with flags=FTW_PHYS and wraps the callback.

namespace LIBC_NAMESPACE_DECL {

// Forward declaration from nftw.cpp.
int nftw(const char *dirpath,
         int (*fn)(const char *, const struct stat *, int, struct FTW *),
         int nopenfd, int flags);

namespace {

// Thread-local storage for the ftw callback adapter.
static thread_local int (*ftw_user_fn)(const char *, const struct stat *, int);

int ftw_nftw_adapter(const char *fpath, const struct stat *sb, int typeflag,
                     struct FTW *) {
  return ftw_user_fn(fpath, sb, typeflag);
}

} // namespace

LLVM_LIBC_FUNCTION(int, ftw,
                   (const char *dirpath,
                    int (*fn)(const char *, const struct stat *, int),
                    int nopenfd)) {
  ftw_user_fn = fn;
  return LIBC_NAMESPACE::nftw(dirpath, ftw_nftw_adapter, nopenfd, FTW_PHYS);
}

} // namespace LIBC_NAMESPACE_DECL