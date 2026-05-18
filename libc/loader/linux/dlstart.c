//===-- Stage 1 dynamic linker bootstrap: self-relocation --------*- C -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Stage 1 of the dynamic linker. This code runs before the dynamic linker
// has been relocated, so it cannot use any global data, make function calls
// through the PLT, or use C++ features. Its sole job is to process RELATIVE
// relocations on the dynamic linker itself so that stage 2 can use normal
// static functions and global data.
//
// This file is intentionally written in C (not C++) because no C++ runtime
// features are available at this point.
//
// Inspired by musl libc's ldso/dlstart.c, adapted to LLVM coding conventions.
//
//===----------------------------------------------------------------------===//

#include <elf.h>
#include <stddef.h>
#include <stdint.h>

// Bring in architecture-specific relocation constants.
#include "loader.h"

// Locate the stage 2 function via a static function pointer. The compiler
// will emit a PC-relative load from .data.rel.ro, which is correct even
// before GOT relocation because stage 2's address is computed as a relative
// offset at link time.
#ifndef GETFUNCSYM
#define GETFUNCSYM(fp, sym, got)                                               \
  do {                                                                         \
    extern void sym(void);                                                     \
    static void (*static_func_ptr)(void) = sym;                                \
    __asm__ __volatile__("" : "+m"(static_func_ptr) : : "memory");             \
    *(fp) = (__typeof__(*(fp)))(uintptr_t) static_func_ptr;                    \
  } while (0)
#endif

/// Stage 1 entry point, called from architecture-specific _dlstart assembly.
///
/// \param sp  Pointer to the initial stack (argc at *sp).
/// \param dynv  Pointer to this DSO's _DYNAMIC section.
///
/// This function:
///  1. Computes the load base address of the dynamic linker.
///  2. Processes DT_REL/DT_RELA/DT_RELR entries, applying only RELATIVE
///     relocations (those that simply add the base address).
///  3. Looks up __dls2 (stage 2) via a static function pointer and calls it.
void _dlstart_c(size_t *sp, size_t *dynv) {
  size_t i, aux[AUX_CNT], dyn[DYN_CNT];
  size_t *rel, rel_size, base;

  int argc = *sp;
  char **argv = (void *)(sp + 1);

  // Skip past argv and the NULL terminator to find envp, then skip past
  // envp to find auxv.
  for (i = argc + 1; argv[i]; i++)
    ;
  size_t *auxv = (void *)(argv + i + 1);

  for (i = 0; i < AUX_CNT; i++)
    aux[i] = 0;
  for (i = 0; auxv[i]; i += 2)
    if (auxv[i] < AUX_CNT)
      aux[auxv[i]] = auxv[i + 1];

  for (i = 0; i < DYN_CNT; i++)
    dyn[i] = 0;
  for (i = 0; dynv[i]; i += 2)
    if (dynv[i] < DYN_CNT)
      dyn[dynv[i]] = dynv[i + 1];

  // Compute the base load address.
  // If we were loaded as the interpreter (PT_INTERP), AT_BASE has our base.
  // If we were invoked directly, compute base from _DYNAMIC vs PT_DYNAMIC.
  base = aux[AT_BASE];
  if (!base) {
    size_t phnum = aux[AT_PHNUM];
    size_t phentsize = aux[AT_PHENT];
    ElfPhdr *ph = (void *)aux[AT_PHDR];
    for (i = phnum; i--; ph = (void *)((char *)ph + phentsize)) {
      if (ph->p_type == PT_DYNAMIC) {
        base = (size_t)dynv - ph->p_vaddr;
        break;
      }
    }
  }

  // Apply REL relocations (used on 32-bit architectures).
  rel = (void *)(base + dyn[DT_REL]);
  rel_size = dyn[DT_RELSZ];
  for (; rel_size; rel += 2, rel_size -= 2 * sizeof(size_t)) {
    if (!IS_RELATIVE(rel[1]))
      continue;
    size_t *rel_addr = (void *)(base + rel[0]);
    *rel_addr += base;
  }

  // Apply RELA relocations (used on 64-bit architectures).
  rel = (void *)(base + dyn[DT_RELA]);
  rel_size = dyn[DT_RELASZ];
  for (; rel_size; rel += 3, rel_size -= 3 * sizeof(size_t)) {
    if (!IS_RELATIVE(rel[1]))
      continue;
    size_t *rel_addr = (void *)(base + rel[0]);
    *rel_addr = base + rel[2];
  }

  // Apply RELR relocations (compact relative relocation format).
  rel = (void *)(base + dyn[DT_RELR]);
  rel_size = dyn[DT_RELRSZ];
  size_t *relr_addr = 0;
  for (; rel_size; rel++, rel_size -= sizeof(size_t)) {
    if ((rel[0] & 1) == 0) {
      relr_addr = (void *)(base + rel[0]);
      *relr_addr++ += base;
    } else {
      for (size_t j = 0, bitmap = rel[0]; bitmap >>= 1; j++)
        if (bitmap & 1)
          relr_addr[j] += base;
      relr_addr += 8 * sizeof(size_t) - 1;
    }
  }

  // Self-relocation is complete. Now we can call stage 2 which uses
  // normal static function calls and global data.
  Stage2Func dls2;
  GETFUNCSYM(&dls2, __dls2, base + dyn[DT_PLTGOT]);
  dls2((void *)base, sp);
}