//===-- i386 relocation constants for the dynamic linker ---------*- C -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_LOADER_LINUX_I386_RELOC_H
#define LLVM_LIBC_LOADER_LINUX_I386_RELOC_H

#include <elf.h>

#define LDSO_ARCH "i386"

#define REL_SYMBOLIC R_386_32
#define REL_OFFSET32 R_386_PC32
#define REL_GOT R_386_GLOB_DAT
#define REL_PLT R_386_JMP_SLOT
#define REL_RELATIVE R_386_RELATIVE
#define REL_COPY R_386_COPY
#define REL_DTPMOD R_386_TLS_DTPMOD32
#define REL_DTPOFF R_386_TLS_DTPOFF32
#define REL_TPOFF R_386_TLS_TPOFF
#define REL_TLSDESC R_386_TLS_DESC

#define CRTJMP(pc, sp)                                                         \
  __asm__ __volatile__("mov %1,%%esp ; jmp *%0"                                \
                       :                                                        \
                       : "r"(pc), "r"(sp)                                      \
                       : "memory")

#endif // LLVM_LIBC_LOADER_LINUX_I386_RELOC_H