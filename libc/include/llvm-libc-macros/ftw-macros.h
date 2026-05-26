//===-- Macros for ftw.h -------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_MACROS_FTW_MACROS_H
#define LLVM_LIBC_MACROS_FTW_MACROS_H

// Type flags for the callback function.
#define FTW_F 1   // Regular file.
#define FTW_D 2   // Directory.
#define FTW_DNR 3 // Unreadable directory.
#define FTW_NS 4  // Unstatable file.
#define FTW_SL 5  // Symbolic link (physical walk).
#define FTW_DP 6  // Directory, all subdirs visited (FTW_DEPTH).
#define FTW_SLN 7 // Dangling symbolic link.

// Flags for nftw.
#define FTW_PHYS 1  // Do not follow symbolic links.
#define FTW_MOUNT 2 // Stay within the same filesystem.
#define FTW_CHDIR 4 // chdir to each directory before reading.
#define FTW_DEPTH 8 // Report directories after their contents.

#endif // LLVM_LIBC_MACROS_FTW_MACROS_H