//===-- Dynamic linker: symbol resolution, loading, relocation ---*- C -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Stages 2 and 3 of the LLVM libc dynamic linker.
//
// Stage 2 (__dls2): Called after self-relocation. Performs symbolic
// relocations on the dynamic linker itself. Can use static functions
// and global data but not extern symbols.
//
// Stage 3 (__dls3): Called with a valid thread pointer. Loads all
// dependencies, performs all relocations, runs constructors, and
// transfers control to the application.
//
// Inspired by musl libc's ldso/dynlink.c, adapted to LLVM conventions.
//
//===----------------------------------------------------------------------===//

#define _GNU_SOURCE
#include <elf.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <link.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "loader.h"

// ===----------------------------------------------------------------------===
// Internal helpers
// ===----------------------------------------------------------------------===

static size_t ldso_page_size;

#ifndef PAGESIZE
#undef PAGE_SIZE
#define PAGE_SIZE ldso_page_size
#endif

#define MAXP2(a, b) (-(-(a) & -(b)))
#define ALIGN(x, y) (((x) + (y) - 1) & -(y))

static void error_noop(const char *fmt, ...) { (void)fmt; }
static void error_impl(const char *fmt, ...) {
  // Minimal error output to stderr.
  va_list ap;
  va_start(ap, fmt);
  // Simple: just write the format string for now.
  // A full implementation would do vdprintf(2, ...).
  (void)write(2, "ld-llvm: error: ", 16);
  (void)write(2, fmt, strlen(fmt));
  (void)write(2, "\n", 1);
  va_end(ap);
}
static void (*error)(const char *, ...) = error_noop;

// A simple strcmp for use in the dynamic linker (avoids depending on libc).
static int dl_strcmp(const char *l, const char *r) {
  for (; *l == *r && *l; l++, r++)
    ;
  return *(unsigned char *)l - *(unsigned char *)r;
}

// ===----------------------------------------------------------------------===
// Symbol hash functions
// ===----------------------------------------------------------------------===

static uint32_t sysv_hash(const char *s0) {
  const unsigned char *s = (const unsigned char *)s0;
  uint_fast32_t h = 0;
  while (*s) {
    h = 16 * h + *s++;
    h ^= (h >> 24) & 0xf0;
  }
  return h & 0xfffffff;
}

static uint32_t gnu_hash(const char *s0) {
  const unsigned char *s = (const unsigned char *)s0;
  uint_fast32_t h = 5381;
  for (; *s; s++)
    h += h * 32 + *s;
  return h;
}

// ===----------------------------------------------------------------------===
// Symbol lookup
// ===----------------------------------------------------------------------===

static ElfSym *sysv_lookup(const char *s, uint32_t h, struct Dso *dso) {
  ElfSym *syms = dso->syms;
  ElfSymIndex *hashtab = dso->hashtab;
  char *strings = dso->strings;
  for (size_t i = hashtab[2 + h % hashtab[0]]; i;
       i = hashtab[2 + hashtab[0] + i]) {
    if (!dl_strcmp(s, strings + syms[i].st_name))
      return syms + i;
  }
  return 0;
}

static ElfSym *gnu_lookup(uint32_t h1, uint32_t *hashtab, struct Dso *dso,
                           const char *s) {
  uint32_t nbuckets = hashtab[0];
  uint32_t *buckets = hashtab + 4 + hashtab[2] * (sizeof(size_t) / 4);
  uint32_t i = buckets[h1 % nbuckets];

  if (!i)
    return 0;

  uint32_t *hashval = buckets + nbuckets + (i - hashtab[1]);

  for (h1 |= 1;; i++) {
    uint32_t h2 = *hashval++;
    if ((h1 == (h2 | 1)) &&
        !dl_strcmp(s, dso->strings + dso->syms[i].st_name))
      return dso->syms + i;
    if (h2 & 1)
      break;
  }

  return 0;
}

static ElfSym *gnu_lookup_filtered(uint32_t h1, uint32_t *hashtab,
                                    struct Dso *dso, const char *s,
                                    uint32_t fofs, size_t fmask) {
  const size_t *bloomwords = (const size_t *)(hashtab + 4);
  size_t f = bloomwords[fofs & (hashtab[2] - 1)];
  if (!(f & fmask))
    return 0;

  f >>= (h1 >> hashtab[3]) % (8 * sizeof(f));
  if (!(f & 1))
    return 0;

  return gnu_lookup(h1, hashtab, dso, s);
}

#define OK_TYPES                                                               \
  (1 << STT_NOTYPE | 1 << STT_OBJECT | 1 << STT_FUNC | 1 << STT_COMMON |     \
   1 << STT_TLS | 1 << STT_GNU_IFUNC)
#define OK_BINDS (1 << STB_GLOBAL | 1 << STB_WEAK | 1 << STB_GNU_UNIQUE)

static struct SymbolDef find_sym(struct Dso *dso, const char *s,
                                  int need_def) {
  uint32_t h = 0;
  uint32_t gh = gnu_hash(s);
  uint32_t gho = gh / (8 * sizeof(size_t));
  size_t ghm = 1ul << (gh % (8 * sizeof(size_t)));
  struct SymbolDef def = {0, 0};
  uint32_t *ght;

  for (; dso; dso = dso->syms_next) {
    ElfSym *sym;
    if ((ght = dso->ghashtab)) {
      sym = gnu_lookup_filtered(gh, ght, dso, s, gho, ghm);
    } else {
      if (!h)
        h = sysv_hash(s);
      sym = sysv_lookup(s, h, dso);
    }
    if (!sym)
      continue;
    if (!sym->st_shndx) {
      if (need_def || (sym->st_info & 0xf) == STT_TLS)
        continue;
    }
    if (!sym->st_value) {
      if ((sym->st_info & 0xf) != STT_TLS)
        continue;
    }
    if (!(1 << (sym->st_info & 0xf) & OK_TYPES))
      continue;
    if (!(1 << (sym->st_info >> 4) & OK_BINDS))
      continue;
    def.sym = sym;
    def.dso = dso;
    break;
  }
  return def;
}

// ===----------------------------------------------------------------------===
// Dynamic section decoding
// ===----------------------------------------------------------------------===

static void decode_vec(size_t *v, size_t *a, size_t cnt) {
  size_t i;
  for (i = 0; i < cnt; i++)
    a[i] = 0;
  for (; v[0]; v += 2)
    if (v[0] - 1 < cnt - 1) {
      if (v[0] < 8 * sizeof(long))
        a[0] |= 1UL << v[0];
      a[v[0]] = v[1];
    }
}

static void decode_dyn(struct Dso *p) {
  size_t dyn[DYN_CNT];
  decode_vec(p->dynv, dyn, DYN_CNT);
  p->syms = (void *)(p->base + dyn[DT_SYMTAB]);
  p->strings = (void *)(p->base + dyn[DT_STRTAB]);
  if (dyn[DT_HASH])
    p->hashtab = (void *)(p->base + dyn[DT_HASH]);
  // DT_GNU_HASH has a high tag value (0x6ffffef5) that exceeds DYN_CNT,
  // so scan the dynamic section directly.
  for (size_t *v = p->dynv; v[0]; v += 2) {
    if (v[0] == DT_GNU_HASH)
      p->ghashtab = (void *)(p->base + v[1]);
  }
}

static void kernel_mapped_dso(struct Dso *p) {
  size_t min_addr = SIZE_MAX, max_addr = 0;
  for (int i = 0; i < p->phnum; i++) {
    ElfPhdr *ph =
        (void *)((char *)p->phdr + (size_t)i * p->phentsize);
    if (ph->p_type == PT_LOAD) {
      if (ph->p_vaddr < min_addr)
        min_addr = ph->p_vaddr;
      if (ph->p_vaddr + ph->p_memsz > max_addr)
        max_addr = ph->p_vaddr + ph->p_memsz;
    }
    if (ph->p_type == PT_GNU_RELRO) {
      p->relro_start = ph->p_vaddr;
      p->relro_end = ph->p_vaddr + ph->p_memsz;
    }
  }
  p->map = p->base + min_addr;
  p->map_len = max_addr - min_addr;
}

// ===----------------------------------------------------------------------===
// Relocation processing
// ===----------------------------------------------------------------------===

static struct Dso ldso;
static struct Dso *head, *tail, *syms_tail;
static size_t tls_cnt, tls_offset, tls_align = 16;

static void do_relocs(struct Dso *dso, size_t *rel, size_t rel_size,
                      size_t stride) {
  unsigned char *base = dso->base;
  ElfSym *syms = dso->syms;
  char *strings = dso->strings;
  int type;
  struct SymbolDef def;
  size_t *reloc_addr;
  size_t sym_val;
  size_t addend;
  int skip_relative = 0;

  if (dso == &ldso && stride == 3 && head == &ldso)
    skip_relative = 1;

  for (; rel_size; rel += stride, rel_size -= stride * sizeof(size_t)) {
    if (skip_relative && IS_RELATIVE(rel[1]))
      continue;
    type = ELF_R_TYPE(rel[1]);
    if (type == 0)
      continue;
    reloc_addr = (void *)(base + rel[0]);

    if (stride > 2) {
      addend = rel[2];
    } else if (type == REL_GOT || type == REL_PLT || type == REL_COPY) {
      addend = 0;
    } else {
      addend = *reloc_addr;
    }

    int sym_index = ELF_R_SYM(rel[1]);
    if (sym_index) {
      ElfSym *sym = syms + sym_index;
      const char *name = strings + sym->st_name;
      struct Dso *ctx = type == REL_COPY ? head->syms_next : head;
      def = (sym->st_info >> 4) == STB_LOCAL
                ? (struct SymbolDef){.sym = sym, .dso = dso}
                : find_sym(ctx, name, type == REL_PLT);
      if (!def.sym && (sym->st_shndx != SHN_UNDEF || sym->st_info >> 4 != STB_WEAK)) {
        error("symbol not found: %s", name);
        continue;
      }
    } else {
      def.sym = 0;
      def.dso = dso;
    }

    sym_val = def.sym ? (size_t)(def.dso->base + def.sym->st_value) : 0;

    // If the symbol is an IFUNC, resolve it by calling the resolver function.
    if (def.sym && (def.sym->st_info & 0xf) == STT_GNU_IFUNC &&
        type != REL_COPY) {
      typedef size_t (*ifunc_resolver_t)(void);
      sym_val = ((ifunc_resolver_t)sym_val)();
    }

    switch (type) {
    case REL_SYMBOLIC:
    case REL_GOT:
    case REL_PLT:
      *reloc_addr = sym_val + addend;
      break;
    case REL_RELATIVE:
      *reloc_addr = (size_t)base + addend;
      break;
#ifdef REL_IRELATIVE
    case REL_IRELATIVE: {
      // IRELATIVE: call the function at (base + addend) to get the
      // final address.
      typedef size_t (*ifunc_resolver_t)(void);
      *reloc_addr = ((ifunc_resolver_t)((size_t)base + addend))();
      break;
    }
#endif
    case REL_COPY:
      if (def.sym)
        memcpy(reloc_addr, (void *)sym_val, def.sym->st_size);
      break;
#ifdef REL_OFFSET32
    case REL_OFFSET32:
      *(uint32_t *)reloc_addr = sym_val + addend - (size_t)reloc_addr;
      break;
#endif
    case REL_DTPMOD:
      *reloc_addr = def.dso ? def.dso->tls_id : 0;
      break;
    case REL_DTPOFF:
      *reloc_addr = def.sym ? def.sym->st_value + addend : 0;
      break;
    case REL_TPOFF:
      if (def.sym)
        *reloc_addr = def.sym->st_value - def.dso->tls.offset + addend;
      break;
    default:
      error("unsupported relocation type %d", type);
      continue;
    }
  }
}

static void do_relr_relocs(struct Dso *dso, size_t *relr, size_t relr_size) {
  if (dso == &ldso)
    return; // Self-relocation was done in _dlstart.
  unsigned char *base = dso->base;
  size_t *reloc_addr;
  for (; relr_size; relr++, relr_size -= sizeof(size_t)) {
    if ((relr[0] & 1) == 0) {
      reloc_addr = (void *)(base + relr[0]);
      *reloc_addr++ += (size_t)base;
    } else {
      int i = 0;
      for (size_t bitmap = relr[0]; (bitmap >>= 1); i++)
        if (bitmap & 1)
          reloc_addr[i] += (size_t)base;
      reloc_addr += 8 * sizeof(size_t) - 1;
    }
  }
}

static void reloc_all(struct Dso *p) {
  for (; p; p = p->next) {
    if (p->relocated)
      continue;

    size_t dyn[DYN_CNT];
    decode_vec(p->dynv, dyn, DYN_CNT);

    // REL relocations.
    if (dyn[DT_REL])
      do_relocs(p, (void *)(p->base + dyn[DT_REL]), dyn[DT_RELSZ], 2);

    // RELA relocations.
    if (dyn[DT_RELA])
      do_relocs(p, (void *)(p->base + dyn[DT_RELA]), dyn[DT_RELASZ], 3);

    // JMPREL (PLT) relocations.
    if (dyn[DT_JMPREL]) {
      size_t stride = (dyn[DT_PLTREL] == DT_RELA) ? 3 : 2;
      do_relocs(p, (void *)(p->base + dyn[DT_JMPREL]), dyn[DT_PLTRELSZ],
                stride);
    }

    // RELR (compact) relocations.
    if (dyn[DT_RELR])
      do_relr_relocs(p, (void *)(p->base + dyn[DT_RELR]), dyn[DT_RELRSZ]);

    p->relocated = 1;
  }
}

// ===----------------------------------------------------------------------===
// Library loading
// ===----------------------------------------------------------------------===

static ElfEhdr *map_library(int fd, struct Dso *dso) {
  struct stat st;
  if (fstat(fd, &st) < 0)
    return 0;

  // Read the ELF header.
  ElfEhdr ehdr;
  if (pread(fd, &ehdr, sizeof(ehdr), 0) != sizeof(ehdr))
    return 0;

  // Verify ELF magic.
  if (ehdr.e_ident[0] != 0x7f || ehdr.e_ident[1] != 'E' ||
      ehdr.e_ident[2] != 'L' || ehdr.e_ident[3] != 'F')
    return 0;

  // Read all program headers.
  size_t phsize = ehdr.e_phnum * ehdr.e_phentsize;
  ElfPhdr phdrs[ehdr.e_phnum];
  if (pread(fd, phdrs, phsize, ehdr.e_phoff) != (ssize_t)phsize)
    return 0;

  // Find the address range needed.
  size_t addr_min = SIZE_MAX, addr_max = 0;
  size_t map_align = PAGE_SIZE;
  size_t tls_image = 0;
  for (int i = 0; i < ehdr.e_phnum; i++) {
    if (phdrs[i].p_type == PT_LOAD) {
      size_t start = phdrs[i].p_vaddr;
      size_t end = start + phdrs[i].p_memsz;
      if (start < addr_min)
        addr_min = start;
      if (end > addr_max)
        addr_max = end;
      if (phdrs[i].p_align > map_align)
        map_align = phdrs[i].p_align;
    }
    if (phdrs[i].p_type == PT_TLS) {
      tls_image = phdrs[i].p_vaddr;
      dso->tls.len = phdrs[i].p_filesz;
      dso->tls.size = phdrs[i].p_memsz;
      dso->tls.align = phdrs[i].p_align;
    }
    if (phdrs[i].p_type == PT_GNU_RELRO) {
      dso->relro_start = phdrs[i].p_vaddr;
      dso->relro_end = phdrs[i].p_vaddr + phdrs[i].p_memsz;
    }
  }
  addr_min &= ~(PAGE_SIZE - 1);
  addr_max = ALIGN(addr_max, PAGE_SIZE);
  size_t map_len = addr_max - addr_min;

  // Reserve the address range.
  unsigned char *map =
      mmap(0, map_len + map_align, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (map == MAP_FAILED)
    return 0;

  // Align the base.
  unsigned char *base = map;
  size_t padding = (size_t)base & (map_align - 1);
  if (padding) {
    munmap(map, map_align - padding);
    base += map_align - padding;
    map_len += padding;
  } else {
    munmap(map + map_len, map_align);
  }
  base -= addr_min;

  // Map each PT_LOAD segment.
  for (int i = 0; i < ehdr.e_phnum; i++) {
    if (phdrs[i].p_type != PT_LOAD)
      continue;

    size_t start = phdrs[i].p_vaddr & ~(PAGE_SIZE - 1);
    size_t end = ALIGN(phdrs[i].p_vaddr + phdrs[i].p_filesz, PAGE_SIZE);
    size_t off_start = phdrs[i].p_offset & ~(PAGE_SIZE - 1);

    int prot = 0;
    if (phdrs[i].p_flags & PF_R)
      prot |= PROT_READ;
    if (phdrs[i].p_flags & PF_W)
      prot |= PROT_WRITE;
    if (phdrs[i].p_flags & PF_X)
      prot |= PROT_EXEC;

    if (mmap(base + start, end - start, prot, MAP_PRIVATE | MAP_FIXED, fd,
             off_start) == MAP_FAILED) {
      munmap(map, map_len);
      return 0;
    }

    // Zero BSS portion.
    size_t data_end = phdrs[i].p_vaddr + phdrs[i].p_filesz;
    size_t bss_end = phdrs[i].p_vaddr + phdrs[i].p_memsz;
    if (bss_end > data_end) {
      // Zero the partial page after data.
      size_t brk = (size_t)(base + data_end);
      size_t pgbrk = ALIGN(brk, PAGE_SIZE);
      if (brk < pgbrk && (phdrs[i].p_flags & PF_W))
        memset((void *)brk, 0, pgbrk - brk);

      // Map anonymous pages for remaining BSS.
      size_t bss_pg_end = ALIGN((size_t)(base + bss_end), PAGE_SIZE);
      if (bss_pg_end > pgbrk) {
        if (mmap((void *)pgbrk, bss_pg_end - pgbrk, prot,
                 MAP_PRIVATE | MAP_FIXED | MAP_ANONYMOUS, -1,
                 0) == MAP_FAILED) {
          munmap(map, map_len);
          return 0;
        }
      }
    }
  }

  dso->base = base;
  dso->map = base + addr_min;
  dso->map_len = map_len;
  dso->phdr = (void *)(base + ehdr.e_phoff);
  dso->phnum = ehdr.e_phnum;
  dso->phentsize = ehdr.e_phentsize;
  dso->dev = st.st_dev;
  dso->ino = st.st_ino;

  // Find the dynamic section.
  for (int i = 0; i < ehdr.e_phnum; i++) {
    if (phdrs[i].p_type == PT_DYNAMIC) {
      dso->dynv = (void *)(base + phdrs[i].p_vaddr);
      break;
    }
  }

  if (tls_image)
    dso->tls.image = base + tls_image;

  return (ElfEhdr *)(dso->base);
}

// ===----------------------------------------------------------------------===
// Library search with DT_RPATH / DT_RUNPATH / LD_LIBRARY_PATH support
// ===----------------------------------------------------------------------===

static const char *ld_library_path;

// Try to open a library by searching a colon-separated list of directories.
static int try_path_list(const char *list, const char *name, char *buf) {
  if (!list)
    return -1;
  size_t nlen = strlen(name);
  while (*list) {
    const char *sep = list;
    while (*sep && *sep != ':')
      sep++;
    size_t plen = (size_t)(sep - list);
    if (plen == 0) {
      // Empty component means current directory.
      plen = 1;
      list = ".";
    }
    if (plen + 1 + nlen < PATH_MAX) {
      memcpy(buf, list, plen);
      buf[plen] = '/';
      memcpy(buf + plen + 1, name, nlen + 1);
      int fd = open(buf, O_RDONLY);
      if (fd >= 0)
        return fd;
    }
    list = sep;
    if (*list == ':')
      list++;
  }
  return -1;
}

// Search for a library file using the full ELF search order:
//   1. DT_RPATH (if DT_RUNPATH is absent)
//   2. LD_LIBRARY_PATH
//   3. DT_RUNPATH
//   4. Default system paths
static int find_library_from(const char *name, struct Dso *needed_by) {
  static const char *search_paths[] = {"/lib", "/usr/lib", "/lib64",
                                       "/usr/lib64", 0};
  char buf[PATH_MAX];
  int fd;

  // If it contains a slash, use as-is.
  for (const char *p = name; *p; p++) {
    if (*p == '/')
      return open(name, O_RDONLY);
  }

  // Extract DT_RPATH and DT_RUNPATH from the requesting DSO.
  const char *rpath = 0;
  const char *runpath = 0;
  if (needed_by && needed_by->dynv && needed_by->strings) {
    int has_runpath = 0;
    // First pass: check if DT_RUNPATH exists (presence disables DT_RPATH).
    for (size_t *v = needed_by->dynv; v[0]; v += 2) {
      if (v[0] == DT_RUNPATH) {
        has_runpath = 1;
        runpath = needed_by->strings + v[1];
      }
      if (v[0] == DT_RPATH)
        rpath = needed_by->strings + v[1];
    }
    // DT_RPATH is only used when DT_RUNPATH is absent.
    if (has_runpath)
      rpath = 0;
  }

  // Step 1: DT_RPATH (only if no DT_RUNPATH).
  fd = try_path_list(rpath, name, buf);
  if (fd >= 0)
    return fd;

  // Step 2: LD_LIBRARY_PATH.
  fd = try_path_list(ld_library_path, name, buf);
  if (fd >= 0)
    return fd;

  // Step 3: DT_RUNPATH.
  fd = try_path_list(runpath, name, buf);
  if (fd >= 0)
    return fd;

  // Step 4: Default system paths.
  for (int i = 0; search_paths[i]; i++) {
    size_t plen = strlen(search_paths[i]);
    size_t nlen = strlen(name);
    if (plen + 1 + nlen >= PATH_MAX)
      continue;
    memcpy(buf, search_paths[i], plen);
    buf[plen] = '/';
    memcpy(buf + plen + 1, name, nlen + 1);
    fd = open(buf, O_RDONLY);
    if (fd >= 0)
      return fd;
  }

  return -1;
}

// Legacy find_library for backward compatibility.
static int find_library(const char *name) {
  return find_library_from(name, 0);
}

static void add_syms(struct Dso *p) {
  if (!syms_tail)
    syms_tail = p;
  else {
    syms_tail->syms_next = p;
    syms_tail = p;
  }
}

static void load_deps(struct Dso *p) {
  for (; p; p = p->next) {
    size_t dyn[DYN_CNT];
    decode_vec(p->dynv, dyn, DYN_CNT);

    // Count DT_NEEDED entries.
    size_t ndeps = 0;
    for (size_t i = 0; p->dynv[i]; i += 2)
      if (p->dynv[i] == DT_NEEDED)
        ndeps++;

    if (!ndeps)
      continue;

    // Allocate deps array.
    // Use a simple static pool for now.
    static struct Dso *dep_pool[256];
    static size_t dep_pool_idx = 0;
    p->deps = &dep_pool[dep_pool_idx];
    p->ndeps_direct = 0;

    for (size_t i = 0; p->dynv[i]; i += 2) {
      if (p->dynv[i] != DT_NEEDED)
        continue;

      const char *name = p->strings + p->dynv[i + 1];

      // Check if already loaded.
      struct Dso *dep = 0;
      for (struct Dso *q = head; q; q = q->next) {
        if (q->name && !dl_strcmp(q->name, name)) {
          dep = q;
          break;
        }
        if (q->shortname && !dl_strcmp(q->shortname, name)) {
          dep = q;
          break;
        }
      }

      if (!dep) {
        int fd = find_library_from(name, p);
        if (fd < 0) {
          error("cannot find dependency: %s", name);
          continue;
        }

        // Allocate DSO struct (simple bump allocator using mmap).
        size_t namelen = strlen(name);
        size_t alloc_size = sizeof(struct Dso) + namelen + 1;
        alloc_size = ALIGN(alloc_size, 16);
        dep = mmap(0, alloc_size, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (dep == MAP_FAILED) {
          close(fd);
          continue;
        }
        memset(dep, 0, alloc_size);
        memcpy(dep->buf, name, namelen + 1);
        dep->name = dep->buf;
        dep->shortname = dep->buf;

        if (!map_library(fd, dep)) {
          close(fd);
          error("failed to map library: %s", name);
          munmap(dep, alloc_size);
          continue;
        }
        close(fd);

        decode_dyn(dep);

        // Add to the DSO list.
        dep->prev = tail;
        tail->next = dep;
        tail = dep;

        add_syms(dep);
      }

      if (dep_pool_idx < 256) {
        dep_pool[dep_pool_idx++] = dep;
        p->ndeps_direct++;
      }
    }
  }
}

// ===----------------------------------------------------------------------===
// Stage 2: Symbolic relocation of the dynamic linker itself
// ===----------------------------------------------------------------------===

extern char __ehdr_start[] __attribute__((weak, visibility("hidden")));

void __dls2(unsigned char *base, size_t *sp) {
  size_t *auxv;
  for (auxv = sp + 1 + *sp + 1; *auxv; auxv++)
    ;
  auxv++;

  ldso.base = base;
  ElfEhdr *ehdr = __ehdr_start ? (void *)__ehdr_start : (void *)ldso.base;
  ldso.name = ldso.shortname = "libc.so";
  ldso.phnum = ehdr->e_phnum;
  ldso.phdr = (void *)(ldso.base + ehdr->e_phoff);
  ldso.phentsize = ehdr->e_phentsize;

  // Find the page size from auxv.
  for (size_t i = 0; auxv[i]; i += 2)
    if (auxv[i] == AT_PAGESZ)
      ldso_page_size = auxv[i + 1];
  if (!ldso_page_size)
    ldso_page_size = 4096;

  kernel_mapped_dso(&ldso);
  decode_dyn(&ldso);

  head = &ldso;
  reloc_all(&ldso);
  ldso.relocated = 0;

  // Call stage 2b via symbol lookup (acts as a compiler barrier).
  struct SymbolDef dls2b_def = find_sym(&ldso, "__dls2b", 0);
  if (dls2b_def.sym) {
    ((Stage3Func)(ldso.base + dls2b_def.sym->st_value))(sp, auxv);
  }
}

// ===----------------------------------------------------------------------===
// Stage 2b: Set up thread pointer
// ===----------------------------------------------------------------------===

// Minimal TLS setup for the dynamic linker's own needs.
// A real implementation would set up the thread pointer via arch_prctl/etc.
// For now, proceed directly to stage 3.
void __dls2b(size_t *sp, size_t *auxv) {
  // TODO: Set up early thread pointer for ldso/libc.
  // For now, proceed directly to stage 3.
  struct SymbolDef dls3_def = find_sym(&ldso, "__dls3", 0);
  if (dls3_def.sym) {
    ((Stage3Func)(ldso.base + dls3_def.sym->st_value))(sp, auxv);
  }
}

// ===----------------------------------------------------------------------===
// Stage 3: Load application and dependencies, transfer control
// ===----------------------------------------------------------------------===

void __dls3(size_t *sp, size_t *auxv) {
  static struct Dso app;
  size_t aux[AUX_CNT];
  size_t i;
  int argc = *sp;
  char **argv = (void *)(sp + 1);
  char **envp = argv + argc + 1;

  // Decode the auxiliary vector.
  for (i = 0; i < AUX_CNT; i++)
    aux[i] = 0;
  for (i = 0; auxv[i]; i += 2)
    if (auxv[i] < AUX_CNT)
      aux[auxv[i]] = auxv[i + 1];

  ldso_page_size = aux[AT_PAGESZ];
  if (!ldso_page_size)
    ldso_page_size = 4096;

  // Activate error reporting.
  error = error_impl;

  // Pick up LD_LIBRARY_PATH from the environment.
  for (char **e = envp; *e; e++) {
    if (!memcmp(*e, "LD_LIBRARY_PATH=", 16)) {
      ld_library_path = *e + 16;
      break;
    }
  }

  // If AT_PHDR != ldso.phdr, the kernel already loaded the main program.
  if (aux[AT_PHDR] != (size_t)ldso.phdr) {
    size_t tls_image = 0;
    ElfPhdr *phdr = app.phdr = (void *)aux[AT_PHDR];
    app.phnum = aux[AT_PHNUM];
    app.phentsize = aux[AT_PHENT];
    for (i = aux[AT_PHNUM]; i;
         i--, phdr = (void *)((char *)phdr + aux[AT_PHENT])) {
      if (phdr->p_type == PT_PHDR)
        app.base = (void *)(aux[AT_PHDR] - phdr->p_vaddr);
      else if (phdr->p_type == PT_TLS) {
        tls_image = phdr->p_vaddr;
        app.tls.len = phdr->p_filesz;
        app.tls.size = phdr->p_memsz;
        app.tls.align = phdr->p_align;
      }
    }
    if (app.tls.size)
      app.tls.image = app.base + tls_image;

    app.name = argv[0] ? argv[0] : "a.out";
    app.kernel_mapped = 1;
    kernel_mapped_dso(&app);

    // Find the dynamic section.
    phdr = app.phdr;
    for (i = 0; i < (size_t)app.phnum; i++,
        phdr = (void *)((char *)phdr + app.phentsize)) {
      if (phdr->p_type == PT_DYNAMIC) {
        app.dynv = (void *)(app.base + phdr->p_vaddr);
        break;
      }
    }
    if (app.dynv)
      decode_dyn(&app);
  } else {
    // Dynamic linker invoked directly as a command.
    // Skip our own argv[0] and load the specified program.
    argv++;
    argc--;
    if (argc < 1) {
      const char *msg = "LLVM libc dynamic linker (" LDSO_ARCH ")\n"
                        "Usage: ld-llvm-" LDSO_ARCH ".so.1 PROGRAM [ARGS]\n";
      (void)write(2, msg, strlen(msg));
      _exit(1);
    }

    int fd = open(argv[0], O_RDONLY);
    if (fd < 0) {
      error("cannot open: %s", argv[0]);
      _exit(1);
    }

    memset(&app, 0, sizeof(app));
    app.name = argv[0];
    if (!map_library(fd, &app)) {
      error("not a valid dynamic program: %s", argv[0]);
      close(fd);
      _exit(1);
    }
    close(fd);
    decode_dyn(&app);
    aux[AT_ENTRY] = (size_t)(app.base +
                             ((ElfEhdr *)app.base)->e_entry);

    // Fix up the stack for the program.
    sp[0] = argc;
  }

  // Build the initial DSO chain: ldso + app.
  app.prev = &ldso;
  ldso.next = &app;
  tail = &app;
  add_syms(&ldso);
  add_syms(&app);

  // Load all dependencies.
  load_deps(&app);

  // Relocate everything. The main program must be relocated last because
  // it may contain COPY relocations depending on library relocations.
  reloc_all(ldso.next);
  reloc_all(&ldso);

  // Run constructors.
  for (struct Dso *p = head; p; p = p->next) {
    if (p->constructed)
      continue;
    p->constructed = 1;

    size_t dyn[DYN_CNT];
    decode_vec(p->dynv, dyn, DYN_CNT);

    if (dyn[DT_INIT]) {
      void (*init)(void) = (void (*)(void))(p->base + dyn[DT_INIT]);
      init();
    }
    if (dyn[DT_INIT_ARRAY]) {
      size_t *arr = (void *)(p->base + dyn[DT_INIT_ARRAY]);
      size_t cnt = dyn[DT_INIT_ARRAYSZ] / sizeof(size_t);
      for (size_t j = 0; j < cnt; j++) {
        void (*fn)(int, char **, char **) = (void *)arr[j];
        if (fn)
          fn(argc, argv, envp);
      }
    }
  }

  // Transfer control to the application entry point.
  size_t entry = aux[AT_ENTRY];
  if (!entry) {
    error("no entry point");
    _exit(1);
  }

  // Use CRTJMP to switch stack and jump to the application.
  // The stack is already set up by the kernel; we just jump.
  CRTJMP((void *)entry, sp);
  __builtin_unreachable();
}

// ===----------------------------------------------------------------------===
// dl_iterate_phdr support
// ===----------------------------------------------------------------------===

// ===----------------------------------------------------------------------===
// Runtime dlopen/dlsym/dlclose/dlerror support
// ===----------------------------------------------------------------------===

static __thread char dl_errbuf[256];
static __thread int dl_errflag;

static void dl_set_error(const char *msg) {
  size_t len = strlen(msg);
  if (len >= sizeof(dl_errbuf))
    len = sizeof(dl_errbuf) - 1;
  memcpy(dl_errbuf, msg, len);
  dl_errbuf[len] = 0;
  dl_errflag = 1;
}

void *__rtld_dlopen(const char *filename, int flags) {
  (void)flags; // TODO: handle RTLD_LAZY, RTLD_NOW, RTLD_GLOBAL, etc.

  if (!filename) {
    // RTLD_DEFAULT: return handle to the main program.
    return head;
  }

  // Check if already loaded.
  for (struct Dso *p = head; p; p = p->next) {
    if (p->name && !dl_strcmp(p->name, filename))
      return p;
    if (p->shortname && !dl_strcmp(p->shortname, filename))
      return p;
  }

  int fd = find_library(filename);
  if (fd < 0) {
    dl_set_error("cannot open shared object");
    return 0;
  }

  // Allocate DSO struct.
  size_t namelen = strlen(filename);
  size_t alloc_size = sizeof(struct Dso) + namelen + 1;
  alloc_size = ALIGN(alloc_size, 16);
  struct Dso *p =
      mmap(0, alloc_size, PROT_READ | PROT_WRITE,
           MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (p == MAP_FAILED) {
    close(fd);
    dl_set_error("out of memory");
    return 0;
  }
  memset(p, 0, alloc_size);
  memcpy(p->buf, filename, namelen + 1);
  p->name = p->buf;
  p->shortname = p->buf;

  if (!map_library(fd, p)) {
    close(fd);
    munmap(p, alloc_size);
    dl_set_error("failed to map shared object");
    return 0;
  }
  close(fd);

  decode_dyn(p);

  // Add to DSO list.
  p->prev = tail;
  tail->next = p;
  tail = p;
  add_syms(p);

  // Load transitive dependencies.
  load_deps(p);

  // Relocate the new library and its dependencies.
  reloc_all(p);

  // Run constructors.
  if (!p->constructed) {
    p->constructed = 1;
    size_t dyn[DYN_CNT];
    decode_vec(p->dynv, dyn, DYN_CNT);
    if (dyn[DT_INIT]) {
      void (*init)(void) = (void (*)(void))(p->base + dyn[DT_INIT]);
      init();
    }
    if (dyn[DT_INIT_ARRAY]) {
      size_t *arr = (void *)(p->base + dyn[DT_INIT_ARRAY]);
      size_t cnt = dyn[DT_INIT_ARRAYSZ] / sizeof(size_t);
      for (size_t j = 0; j < cnt; j++) {
        void (*fn)(void) = (void (*)(void))arr[j];
        if (fn)
          fn();
      }
    }
  }

  return p;
}

void *__rtld_dlsym(void *handle, const char *symbol) {
  struct Dso *dso;

  if (!handle || handle == (void *)-1l /* RTLD_DEFAULT */) {
    dso = head;
  } else {
    dso = (struct Dso *)handle;
  }

  struct SymbolDef def = find_sym(dso, symbol, 1);
  if (!def.sym) {
    dl_set_error("symbol not found");
    return 0;
  }

  return (void *)(def.dso->base + def.sym->st_value);
}

int __rtld_dlclose(void *handle) {
  if (!handle) {
    dl_set_error("invalid handle");
    return -1;
  }

  struct Dso *p = (struct Dso *)handle;

  // Run destructors.
  size_t dyn[DYN_CNT];
  decode_vec(p->dynv, dyn, DYN_CNT);
  if (dyn[DT_FINI_ARRAY]) {
    size_t *arr = (void *)(p->base + dyn[DT_FINI_ARRAY]);
    size_t cnt = dyn[DT_FINI_ARRAYSZ] / sizeof(size_t);
    for (size_t i = cnt; i > 0; i--) {
      void (*fn)(void) = (void (*)(void))arr[i - 1];
      if (fn)
        fn();
    }
  }
  if (dyn[DT_FINI]) {
    void (*fini)(void) = (void (*)(void))(p->base + dyn[DT_FINI]);
    fini();
  }

  // Unmap the library.
  if (p->map && p->map_len && !p->kernel_mapped) {
    munmap(p->map, p->map_len);
  }

  // Remove from DSO list.
  if (p->prev)
    p->prev->next = p->next;
  if (p->next)
    p->next->prev = p->prev;
  if (tail == p)
    tail = p->prev;

  // TODO: properly free the DSO struct.
  return 0;
}

char *__rtld_dlerror(void) {
  if (!dl_errflag)
    return 0;
  dl_errflag = 0;
  return dl_errbuf;
}

// ===----------------------------------------------------------------------===
// dl_iterate_phdr support
// ===----------------------------------------------------------------------===

int dl_iterate_phdr(int (*callback)(struct dl_phdr_info *, size_t, void *),
                    void *data) {
  int ret = 0;
  for (struct Dso *p = head; p; p = p->next) {
    struct dl_phdr_info info;
    info.dlpi_addr = (uintptr_t)p->base;
    info.dlpi_name = p->name ? p->name : "";
    info.dlpi_phdr = p->phdr;
    info.dlpi_phnum = p->phnum;
    ret = callback(&info, sizeof(info), data);
    if (ret)
      break;
  }
  return ret;
}