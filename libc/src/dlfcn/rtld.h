//===-- Runtime loader interface for dlfcn functions -------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This header provides the interface between the dlfcn functions (dlopen,
// dlsym, etc.) and the runtime loader (libc/loader/linux/dynlink.c).
//
// When LLVM_LIBC_ENABLE_SHARED is defined, the dlfcn functions delegate to
// the runtime loader. Otherwise, they return stubs.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC_DLFCN_RTLD_H
#define LLVM_LIBC_SRC_DLFCN_RTLD_H

#include "src/__support/macros/config.h"

// The runtime loader provides these C functions when shared library
// support is enabled. They are defined in libc/loader/linux/dynlink.c.
extern "C" {

/// Open a shared library at runtime.
/// Returns an opaque handle or nullptr on failure.
void *__rtld_dlopen(const char *filename, int flags);

/// Look up a symbol in a shared library.
/// \param handle  Library handle from dlopen, or RTLD_DEFAULT/RTLD_NEXT.
/// \param symbol  Symbol name to look up.
/// Returns the symbol address or nullptr.
void *__rtld_dlsym(void *handle, const char *symbol);

/// Close a shared library handle.
/// Returns 0 on success, non-zero on error.
int __rtld_dlclose(void *handle);

/// Return the last dlfcn error message, or nullptr if no error.
char *__rtld_dlerror(void);

} // extern "C"

#endif // LLVM_LIBC_SRC_DLFCN_RTLD_H