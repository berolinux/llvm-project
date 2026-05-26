/*===--- hlc_rts.h - HLC Runtime System Header ----------------------------===*\
|*                                                                            *|
|* Part of the LLVM Project, under the Apache License v2.0 with LLVM          *|
|* Exceptions.  See https://llvm.org/LICENSE.txt for license information.      *|
|* SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception                    *|
|*                                                                            *|
\*===----------------------------------------------------------------------===*/

#ifndef HLC_RUNTIME_HLC_RTS_H
#define HLC_RUNTIME_HLC_RTS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Initialise and shut down the runtime system. */
void hlc_rts_init(void);
void hlc_rts_shutdown(void);

/* Allocate Size bytes on the managed heap. */
void *hlc_alloc(int64_t Size);

/* I/O primitives. */
void hlc_putStrLn(const char *Str);
void hlc_putStr(const char *Str);
void hlc_print_int(int64_t Val);
void hlc_print_double(double Val);

/* Abort with an error message (Haskell's error function). */
void hlc_error(const char *Msg);

/* String allocation: copy a C string to the managed heap. */
char *hlc_alloc_string(const char *Src);

/* show for Int (returns a heap-allocated string). */
char *hlc_show_int(int64_t Val);

/* String append (returns a heap-allocated string). */
char *hlc_string_append(const char *A, const char *B);

/* String equality (returns 1 for equal, 0 otherwise). */
int64_t hlc_string_eq(const char *A, const char *B);

#ifdef __cplusplus
}
#endif

#endif /* HLC_RUNTIME_HLC_RTS_H */
