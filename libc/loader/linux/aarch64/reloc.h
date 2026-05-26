//===-- aarch64 relocation constants for the dynamic linker ------*- C -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_LOADER_LINUX_AARCH64_RELOC_H
#define LLVM_LIBC_LOADER_LINUX_AARCH64_RELOC_H

#include <elf.h>

#define LDSO_ARCH "aarch64"

#define REL_SYMBOLIC R_AARCH64_ABS64
#define REL_GOT R_AARCH64_GLOB_DAT
#define REL_PLT R_AARCH64_JUMP_SLOT
#define REL_RELATIVE R_AARCH64_RELATIVE
#define REL_COPY R_AARCH64_COPY
#define REL_DTPMOD R_AARCH64_TLS_DTPMOD
#define REL_DTPOFF R_AARCH64_TLS_DTPREL
#define REL_TPOFF R_AARCH64_TLS_TPREL
#define REL_TLSDESC R_AARCH64_TLSDESC
#define REL_IRELATIVE R_AARCH64_IRELATIVE

#define CRTJMP(pc, sp)                                                         \
  __asm__ __volatile__("mov sp,%1 ; br %0" : : "r"(pc), "r"(sp) : "memory")

#endif // LLVM_LIBC_LOADER_LINUX_AARCH64_RELOC_H