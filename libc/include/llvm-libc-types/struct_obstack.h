//===-- Definition of struct obstack (GNU extension) ----------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_TYPES_STRUCT_OBSTACK_H
#define LLVM_LIBC_TYPES_STRUCT_OBSTACK_H

#include "llvm-libc-types/size_t.h"
#include <stddef.h>

// Internal chunk structure.
struct _obstack_chunk {
  char *limit;
  struct _obstack_chunk *prev;
  char contents[4]; // Flexible member workaround.
};

struct obstack {
  size_t chunk_size;
  struct _obstack_chunk *chunk;
  char *object_base;
  char *next_free;
  char *chunk_limit;
  union {
    size_t i;
    void *p;
  } temp;
  size_t alignment_mask;
  struct _obstack_chunk *(*chunkfun)(void *, size_t);
  void (*freefun)(void *, struct _obstack_chunk *);
  void *extra_arg;
  unsigned use_extra_arg : 1;
  unsigned maybe_empty_object : 1;
  unsigned alloc_failed : 1;
};

// Obstack macros - these are the standard GNU obstack interface.
// Many programs use these macros directly.

#define obstack_base(h) ((void *)(h)->object_base)
#define obstack_chunk_size(h) ((h)->chunk_size)
#define obstack_next_free(h) ((h)->next_free)
#define obstack_alignment_mask(h) ((h)->alignment_mask)
#define obstack_object_size(h)                                                 \
  ((size_t)((h)->next_free - (h)->object_base))
#define obstack_room(h) ((size_t)((h)->chunk_limit - (h)->next_free))

#define obstack_empty_p(h)                                                     \
  ((h)->chunk->prev == 0 &&                                                    \
   (h)->next_free == __PTR_ALIGN((char *)(h)->chunk,                           \
                                 (h)->chunk->contents, (h)->alignment_mask))

// Alignment helper.
#define __PTR_ALIGN(B, P, A) ((B) + (((P) - (B) + (A)) & ~(A)))

#define obstack_init(h) _obstack_begin((h), 0, 0, 0, 0)
#define obstack_begin(h, size)                                                 \
  _obstack_begin((h), (size), 0,                                              \
                 (struct _obstack_chunk * (*)(void *, size_t))0,               \
                 (void (*)(void *, struct _obstack_chunk *))0)

#define obstack_1grow(h, datum)                                                \
  (((h)->next_free + 1 > (h)->chunk_limit)                                     \
       ? (_obstack_newchunk((h), 1), *(h)->next_free++ = (datum))              \
       : (*(h)->next_free++ = (datum)))

#define obstack_grow(h, where, length)                                         \
  (((h)->next_free + (length) > (h)->chunk_limit)                              \
       ? (_obstack_newchunk((h), (length)),                                    \
          __builtin_memcpy((h)->next_free, (where), (length)),                 \
          (h)->next_free += (length), (void)0)                                 \
       : (__builtin_memcpy((h)->next_free, (where), (length)),                 \
          (h)->next_free += (length), (void)0))

#define obstack_grow0(h, where, length)                                        \
  (((h)->next_free + (length) + 1 > (h)->chunk_limit)                          \
       ? (_obstack_newchunk((h), (length) + 1),                                \
          __builtin_memcpy((h)->next_free, (where), (length)),                 \
          (h)->next_free += (length), *(h)->next_free++ = 0, (void)0)          \
       : (__builtin_memcpy((h)->next_free, (where), (length)),                 \
          (h)->next_free += (length), *(h)->next_free++ = 0, (void)0))

#define obstack_blank(h, length)                                               \
  (((h)->next_free + (length) > (h)->chunk_limit)                              \
       ? (_obstack_newchunk((h), (length)),                                    \
          (h)->next_free += (length), (void)0)                                 \
       : ((h)->next_free += (length), (void)0))

#define obstack_alloc(h, length) (obstack_blank((h), (length)), obstack_finish((h)))
#define obstack_copy(h, where, length)                                         \
  (obstack_grow((h), (where), (length)), obstack_finish((h)))
#define obstack_copy0(h, where, length)                                        \
  (obstack_grow0((h), (where), (length)), obstack_finish((h)))

#define obstack_finish(h)                                                      \
  (((h)->temp.p = (h)->object_base),                                           \
   (h)->next_free = __PTR_ALIGN((char *)(h)->chunk,                            \
                                (h)->next_free, (h)->alignment_mask),          \
   (((h)->next_free > (h)->chunk_limit)                                        \
        ? ((h)->next_free = (h)->chunk_limit)                                  \
        : (void)0),                                                            \
   (h)->object_base = (h)->next_free, (h)->temp.p)

#define obstack_free(h, obj) _obstack_free((h), (obj))

#define obstack_int_grow(h, datum)                                             \
  (((h)->next_free + sizeof(int) > (h)->chunk_limit)                           \
       ? (_obstack_newchunk((h), sizeof(int)),                                 \
          __builtin_memcpy((h)->next_free, &(datum), sizeof(int)),             \
          (h)->next_free += sizeof(int), (void)0)                              \
       : (__builtin_memcpy((h)->next_free, &(datum), sizeof(int)),             \
          (h)->next_free += sizeof(int), (void)0))

#define obstack_ptr_grow(h, datum)                                             \
  (((h)->next_free + sizeof(void *) > (h)->chunk_limit)                        \
       ? (_obstack_newchunk((h), sizeof(void *)),                              \
          __builtin_memcpy((h)->next_free, &(datum), sizeof(void *)),          \
          (h)->next_free += sizeof(void *), (void)0)                           \
       : (__builtin_memcpy((h)->next_free, &(datum), sizeof(void *)),          \
          (h)->next_free += sizeof(void *), (void)0))

#ifdef __cplusplus
extern "C" {
#endif

int _obstack_begin(struct obstack *, size_t, size_t,
                   struct _obstack_chunk *(*)(void *, size_t),
                   void (*)(void *, struct _obstack_chunk *));
void _obstack_newchunk(struct obstack *, size_t);
void _obstack_free(struct obstack *, void *);
void obstack_printf_grow(struct obstack *, const char *, ...);

#ifdef __cplusplus
}
#endif

#endif // LLVM_LIBC_TYPES_STRUCT_OBSTACK_H