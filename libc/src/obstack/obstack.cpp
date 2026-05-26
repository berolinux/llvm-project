//===-- Implementation of GNU obstack functions ---------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// GNU obstack is a stack-like memory allocator that allows efficient
// incremental growing of objects. This is commonly used by programs like
// GCC, binutils, and other GNU tools.
//
//===----------------------------------------------------------------------===//

#include <obstack.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

// Default chunk size.
static constexpr size_t kDefaultChunkSize = 4096;
static constexpr size_t kDefaultAlignment = alignof(max_align_t) - 1;

static struct _obstack_chunk *default_alloc(void *, size_t size) {
  return static_cast<struct _obstack_chunk *>(malloc(size));
}

static void default_free(void *, struct _obstack_chunk *chunk) { free(chunk); }

extern "C" {

int _obstack_begin(struct obstack *h, size_t size, size_t alignment,
                   struct _obstack_chunk *(*chunkfun)(void *, size_t),
                   void (*freefun)(void *, struct _obstack_chunk *)) {
  if (!chunkfun)
    chunkfun = default_alloc;
  if (!freefun)
    freefun = default_free;

  h->chunkfun = chunkfun;
  h->freefun = freefun;
  h->chunk_size = size ? size : kDefaultChunkSize;
  h->alignment_mask = alignment ? alignment - 1 : kDefaultAlignment;
  h->use_extra_arg = 0;
  h->extra_arg = nullptr;
  h->maybe_empty_object = 0;
  h->alloc_failed = 0;

  struct _obstack_chunk *chunk = chunkfun(nullptr, h->chunk_size);
  if (!chunk) {
    h->alloc_failed = 1;
    return 0;
  }
  h->chunk = chunk;
  chunk->prev = nullptr;
  chunk->limit = reinterpret_cast<char *>(chunk) + h->chunk_size;

  char *base = __PTR_ALIGN(reinterpret_cast<char *>(chunk), chunk->contents,
                           h->alignment_mask);
  h->object_base = base;
  h->next_free = base;
  h->chunk_limit = chunk->limit;
  return 1;
}

void _obstack_newchunk(struct obstack *h, size_t length) {
  size_t obj_size = static_cast<size_t>(h->next_free - h->object_base);
  size_t new_size = obj_size + length;
  // At least double the chunk size, or fit the new size.
  size_t chunk_size = h->chunk_size;
  if (new_size + sizeof(struct _obstack_chunk) + 16 > chunk_size)
    chunk_size = new_size + sizeof(struct _obstack_chunk) + 16;
  if (chunk_size < h->chunk_size * 2)
    chunk_size = h->chunk_size * 2;

  struct _obstack_chunk *new_chunk;
  if (h->use_extra_arg)
    new_chunk = h->chunkfun(h->extra_arg, chunk_size);
  else
    new_chunk = h->chunkfun(nullptr, chunk_size);

  if (!new_chunk) {
    h->alloc_failed = 1;
    return;
  }

  new_chunk->prev = h->chunk;
  new_chunk->limit = reinterpret_cast<char *>(new_chunk) + chunk_size;
  h->chunk = new_chunk;
  h->chunk_limit = new_chunk->limit;

  char *new_base =
      __PTR_ALIGN(reinterpret_cast<char *>(new_chunk), new_chunk->contents,
                  h->alignment_mask);

  // Copy the partially-built object to the new chunk.
  if (obj_size > 0)
    memcpy(new_base, h->object_base, obj_size);

  // If the old chunk had only this object, we might free it (if empty).
  // However, standard obstack behavior keeps old chunks until obstack_free.

  h->object_base = new_base;
  h->next_free = new_base + obj_size;
}

void _obstack_free(struct obstack *h, void *obj) {
  struct _obstack_chunk *lp = h->chunk;

  // Find the chunk containing obj.
  while (lp != nullptr) {
    char *chunk_start = reinterpret_cast<char *>(lp);
    if (static_cast<char *>(obj) >= chunk_start &&
        static_cast<char *>(obj) < lp->limit) {
      // Found the chunk. Free all chunks above this one.
      break;
    }
    struct _obstack_chunk *prev = lp->prev;
    if (h->use_extra_arg)
      h->freefun(h->extra_arg, lp);
    else
      h->freefun(nullptr, lp);
    lp = prev;
  }

  if (lp) {
    h->chunk = lp;
    h->object_base = static_cast<char *>(obj);
    h->next_free = static_cast<char *>(obj);
    h->chunk_limit = lp->limit;
  } else {
    // obj not found, or freeing everything. Reset to empty state.
    // Allocate a fresh chunk.
    struct _obstack_chunk *chunk;
    if (h->use_extra_arg)
      chunk = h->chunkfun(h->extra_arg, h->chunk_size);
    else
      chunk = h->chunkfun(nullptr, h->chunk_size);
    if (chunk) {
      chunk->prev = nullptr;
      chunk->limit = reinterpret_cast<char *>(chunk) + h->chunk_size;
      h->chunk = chunk;
      char *base = __PTR_ALIGN(reinterpret_cast<char *>(chunk),
                               chunk->contents, h->alignment_mask);
      h->object_base = base;
      h->next_free = base;
      h->chunk_limit = chunk->limit;
    }
  }
}

} // extern "C"