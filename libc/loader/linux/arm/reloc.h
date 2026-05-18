//===-- ARM relocation constants for the dynamic linker ----------*- C -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_LOADER_LINUX_ARM_RELOC_H
#define LLVM_LIBC_LOADER_LINUX_ARM_RELOC_H

#include <elf.h>

#if __ARM_PCS_VFP
#define LDSO_ARCH "armhf"
#else
#define LDSO_ARCH "arm"
#endif

#define REL_SYMBOLIC R_ARM_ABS32
#define REL_GOT R_ARM_GLOB_DAT
#define REL_PLT R_ARM_JUMP_SLOT
#define REL_RELATIVE R_ARM_RELATIVE
#define REL_COPY R_ARM_COPY
#define REL_DTPMOD R_ARM_TLS_DTPMOD32
#define REL_DTPOFF R_ARM_TLS_DTPOFF32
#define REL_TPOFF R_ARM_TLS_TPOFF32
#define REL_TLSDESC R_ARM_TLS_DESC

#define CRTJMP(pc, sp)                                                         \
  __asm__ __volatile__("mov sp,%1 ; bx %0" : : "r"(pc), "r"(sp) : "memory")

#endif // LLVM_LIBC_LOADER_LINUX_ARM_RELOC_H