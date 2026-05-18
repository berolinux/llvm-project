//===-- powerpc64 relocation constants for the dynamic linker ----*- C -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_LOADER_LINUX_POWERPC64_RELOC_H
#define LLVM_LIBC_LOADER_LINUX_POWERPC64_RELOC_H

#include <elf.h>

#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#define LDSO_ARCH "powerpc64le"
#else
#define LDSO_ARCH "powerpc64"
#endif

#define REL_SYMBOLIC R_PPC64_ADDR64
#define REL_GOT R_PPC64_GLOB_DAT
#define REL_PLT R_PPC64_JMP_SLOT
#define REL_RELATIVE R_PPC64_RELATIVE
#define REL_COPY R_PPC64_COPY
#define REL_DTPMOD R_PPC64_DTPMOD64
#define REL_DTPOFF R_PPC64_DTPREL64
#define REL_TPOFF R_PPC64_TPREL64

#define CRTJMP(pc, sp)                                                         \
  __asm__ __volatile__("mr 1,%1; mr 12,%0; mtctr 12; bctrl"                    \
                       :                                                        \
                       : "r"(pc), "r"(sp)                                      \
                       : "memory")

#endif // LLVM_LIBC_LOADER_LINUX_POWERPC64_RELOC_H