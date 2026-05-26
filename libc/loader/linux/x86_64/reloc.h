//===-- x86_64 relocation constants for the dynamic linker ------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_LOADER_LINUX_X86_64_RELOC_H
#define LLVM_LIBC_LOADER_LINUX_X86_64_RELOC_H

#include <elf.h>

#define LDSO_ARCH "x86_64"

#define REL_SYMBOLIC R_X86_64_64
#define REL_OFFSET32 R_X86_64_PC32
#define REL_GOT R_X86_64_GLOB_DAT
#define REL_PLT R_X86_64_JUMP_SLOT
#define REL_RELATIVE R_X86_64_RELATIVE
#define REL_COPY R_X86_64_COPY
#define REL_DTPMOD R_X86_64_DTPMOD64
#define REL_DTPOFF R_X86_64_DTPOFF64
#define REL_TPOFF R_X86_64_TPOFF64
#define REL_TLSDESC R_X86_64_TLSDESC
#define REL_IRELATIVE R_X86_64_IRELATIVE

// Jump to application entry point, switching to the given stack pointer.
#define CRTJMP(pc, sp)                                                         \
  __asm__ __volatile__("mov %1,%%rsp ; jmp *%0"                                \
                       :                                                        \
                       : "r"(pc), "r"(sp)                                      \
                       : "memory")

#endif // LLVM_LIBC_LOADER_LINUX_X86_64_RELOC_H