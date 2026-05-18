//===-- riscv64 relocation constants for the dynamic linker ------*- C -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_LOADER_LINUX_RISCV64_RELOC_H
#define LLVM_LIBC_LOADER_LINUX_RISCV64_RELOC_H

#include <elf.h>

#define LDSO_ARCH "riscv64"

#define REL_SYMBOLIC R_RISCV_64
#define REL_PLT R_RISCV_JUMP_SLOT
#define REL_RELATIVE R_RISCV_RELATIVE
#define REL_COPY R_RISCV_COPY
#define REL_DTPMOD R_RISCV_TLS_DTPMOD64
#define REL_DTPOFF R_RISCV_TLS_DTPREL64
#define REL_TPOFF R_RISCV_TLS_TPREL64
// R_RISCV_TLSDESC may not be defined in older elf.h headers.
#ifdef R_RISCV_TLSDESC
#define REL_TLSDESC R_RISCV_TLSDESC
#endif

#define CRTJMP(pc, sp)                                                         \
  __asm__ __volatile__("mv sp, %1 ; jr %0" : : "r"(pc), "r"(sp) : "memory")

#endif // LLVM_LIBC_LOADER_LINUX_RISCV64_RELOC_H