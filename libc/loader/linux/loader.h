//===-- Internal data structures for the dynamic linker ----------*- C -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This header defines the internal data structures used by the LLVM libc
// dynamic linker / runtime loader. The design is inspired by musl libc but
// adapted to LLVM coding style.
//
// NOTE: This file is used very early in startup before C++ runtime features
// are available. Keep it C-compatible where possible.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_LOADER_LINUX_LOADER_H
#define LLVM_LIBC_LOADER_LINUX_LOADER_H

#include <elf.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

// Architecture-specific relocation definitions.
#if defined(__x86_64__) && defined(__ILP32__)
#include "x32/reloc.h"
#elif defined(__x86_64__)
#include "x86_64/reloc.h"
#elif defined(__aarch64__)
#include "aarch64/reloc.h"
#elif defined(__riscv) && __riscv_xlen == 64
#include "riscv64/reloc.h"
#elif defined(__arm__)
#include "arm/reloc.h"
#elif defined(__i386__)
#include "i386/reloc.h"
#elif defined(__loongarch64)
#include "loongarch64/reloc.h"
#elif defined(__powerpc64__)
#include "powerpc64/reloc.h"
#else
#error "Unsupported architecture for dynamic linker"
#endif

// ELF type aliases based on word size.
#if UINTPTR_MAX == 0xffffffff
typedef Elf32_Ehdr ElfEhdr;
typedef Elf32_Phdr ElfPhdr;
typedef Elf32_Sym ElfSym;
typedef Elf32_Rel ElfRel;
typedef Elf32_Rela ElfRela;
typedef Elf32_Dyn ElfDyn;
typedef Elf32_Word ElfSymIndex;
#define ELF_R_TYPE(x) ((x) & 0xff)
#define ELF_R_SYM(x) ((x) >> 8)
#define ELF_R_INFO ELF32_R_INFO
#else
typedef Elf64_Ehdr ElfEhdr;
typedef Elf64_Phdr ElfPhdr;
typedef Elf64_Sym ElfSym;
typedef Elf64_Rel ElfRel;
typedef Elf64_Rela ElfRela;
typedef Elf64_Dyn ElfDyn;
typedef Elf64_Word ElfSymIndex;
#define ELF_R_TYPE(x) ((x) & 0x7fffffff)
#define ELF_R_SYM(x) ((x) >> 32)
#define ELF_R_INFO ELF64_R_INFO
#endif

// Default relocation enum values that will never match a real relocation type.
// Architecture reloc.h headers override the ones they support.
enum {
  REL_NONE_SENTINEL = 0,
#ifndef REL_SYMBOLIC
  REL_SYMBOLIC = -100,
#endif
#ifndef REL_GOT
  REL_GOT = -99,
#endif
#ifndef REL_PLT
  REL_PLT = -98,
#endif
#ifndef REL_RELATIVE
  REL_RELATIVE = -97,
#endif
#ifndef REL_COPY
  REL_COPY = -96,
#endif
#ifndef REL_DTPMOD
  REL_DTPMOD = -95,
#endif
#ifndef REL_DTPOFF
  REL_DTPOFF = -94,
#endif
#ifndef REL_TPOFF
  REL_TPOFF = -93,
#endif
#ifndef REL_TLSDESC
  REL_TLSDESC = -92,
#endif
#ifndef REL_OFFSET32
  REL_OFFSET32 = -91,
#endif
#ifndef REL_IRELATIVE
  REL_IRELATIVE = -90,
#endif
};

#define IS_RELATIVE(x) (ELF_R_TYPE(x) == REL_RELATIVE)

#define AUX_CNT 32
#define DYN_CNT 37

// A loaded shared object.
struct Dso {
  unsigned char *base;
  char *name;
  size_t *dynv;       // Pointer to the .dynamic section entries.
  struct Dso *next;
  struct Dso *prev;

  ElfPhdr *phdr;
  int phnum;
  size_t phentsize;
  ElfSym *syms;       // Symbol table.
  ElfSymIndex *hashtab; // SysV hash table.
  uint32_t *ghashtab; // GNU hash table.
  char *strings;      // String table.

  struct Dso *syms_next; // Global symbol chain.

  unsigned char *map;
  size_t map_len;
  dev_t dev;
  ino_t ino;

  char relocated;
  char constructed;
  char kernel_mapped;

  struct Dso **deps;
  struct Dso *needed_by;
  size_t ndeps_direct;

  // TLS information.
  struct {
    void *image;
    size_t len;      // Initialized data size.
    size_t size;     // Total TLS size (including BSS).
    size_t align;
    size_t offset;
  } tls;
  size_t tls_id;

  size_t relro_start;
  size_t relro_end;

  char *shortname;
  char buf[];
};

// Result of a symbol lookup.
struct SymbolDef {
  ElfSym *sym;
  struct Dso *dso;
};

// Stage function types for the multi-stage dynamic linker bootstrap.
typedef void (*Stage2Func)(unsigned char *, size_t *);
typedef void (*Stage3Func)(size_t *, size_t *);

#endif // LLVM_LIBC_LOADER_LINUX_LOADER_H