/*===--- gc.h - HLC Garbage Collector Header ------------------------------===*\
|*                                                                            *|
|* Part of the LLVM Project, under the Apache License v2.0 with LLVM          *|
|* Exceptions.  See https://llvm.org/LICENSE.txt for license information.      *|
|* SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception                    *|
|*                                                                            *|
\*===----------------------------------------------------------------------===*/

/*
 * Simple bump-pointer allocator with arena-based collection.
 * This is a minimal GC suitable for short-running programs:
 * it allocates from a large arena and frees everything at shutdown.
 *
 * A production compiler would replace this with a generational
 * copying or mark-compact collector.
 */

#ifndef HLC_RUNTIME_GC_H
#define HLC_RUNTIME_GC_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

void hlc_gc_init(void);
void hlc_gc_shutdown(void);
void *hlc_gc_alloc(size_t Size);

#ifdef __cplusplus
}
#endif

#endif /* HLC_RUNTIME_GC_H */
