//===-- loongarch64 relocation constants for the dynamic linker --*- C -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_LOADER_LINUX_LOONGARCH64_RELOC_H
#define LLVM_LIBC_LOADER_LINUX_LOONGARCH64_RELOC_H

#include <elf.h>

#define LDSO_ARCH "loongarch64"

#define REL_SYMBOLIC R_LARCH_64
#define REL_PLT R_LARCH_JUMP_SLOT
#define REL_RELATIVE R_LARCH_RELATIVE
#define REL_COPY R_LARCH_COPY
#define REL_DTPMOD R_LARCH_TLS_DTPMOD64
#define REL_DTPOFF R_LARCH_TLS_DTPREL64
#define REL_TPOFF R_LARCH_TLS_TPREL64
// R_LARCH_TLS_DESC64 may not be defined in older elf.h headers.
#ifdef R_LARCH_TLS_DESC64
#define REL_TLSDESC R_LARCH_TLS_DESC64
#endif

#define CRTJMP(pc, sp)                                                         \
  __asm__ __volatile__("move $sp, %1 ; jr %0"                                  \
                       :                                                        \
                       : "r"(pc), "r"(sp)                                      \
                       : "memory")

#endif // LLVM_LIBC_LOADER_LINUX_LOONGARCH64_RELOC_H