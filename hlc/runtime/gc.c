/*===--- gc.c - HLC Garbage Collector Implementation ----------------------===*\
|*                                                                            *|
|* Part of the LLVM Project, under the Apache License v2.0 with LLVM          *|
|* Exceptions.  See https://llvm.org/LICENSE.txt for license information.      *|
|* SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception                    *|
|*                                                                            *|
\*===----------------------------------------------------------------------===*/

#include "gc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Arena parameters. */
#define HLC_ARENA_SIZE (256 * 1024 * 1024) /* 256 MiB initial arena */

typedef struct Arena {
  char *Base;
  size_t Capacity;
  size_t Used;
  struct Arena *Next;
} Arena;

static Arena *CurrentArena = NULL;

static Arena *createArena(size_t Capacity) {
  Arena *A = (Arena *)malloc(sizeof(Arena));
  if (!A) {
    fprintf(stderr, "hlc: out of memory (arena header)\n");
    abort();
  }
  A->Base = (char *)malloc(Capacity);
  if (!A->Base) {
    fprintf(stderr, "hlc: out of memory (arena %zu bytes)\n", Capacity);
    abort();
  }
  A->Capacity = Capacity;
  A->Used = 0;
  A->Next = NULL;
  return A;
}

void hlc_gc_init(void) {
  if (!CurrentArena)
    CurrentArena = createArena(HLC_ARENA_SIZE);
}

void hlc_gc_shutdown(void) {
  Arena *A = CurrentArena;
  while (A) {
    Arena *Next = A->Next;
    free(A->Base);
    free(A);
    A = Next;
  }
  CurrentArena = NULL;
}

void *hlc_gc_alloc(size_t Size) {
  /* Align to 8 bytes. */
  Size = (Size + 7) & ~(size_t)7;

  if (!CurrentArena)
    hlc_gc_init();

  if (CurrentArena->Used + Size > CurrentArena->Capacity) {
    /* Allocate a new arena. */
    size_t NewCap = CurrentArena->Capacity * 2;
    if (NewCap < Size + 64)
      NewCap = Size + 64;
    Arena *New = createArena(NewCap);
    New->Next = CurrentArena;
    CurrentArena = New;
  }

  void *Ptr = CurrentArena->Base + CurrentArena->Used;
  CurrentArena->Used += Size;
  memset(Ptr, 0, Size);
  return Ptr;
}
