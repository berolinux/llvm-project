/*===--- hlc_rts.c - HLC Runtime System Implementation --------------------===*\
|*                                                                            *|
|* Part of the LLVM Project, under the Apache License v2.0 with LLVM          *|
|* Exceptions.  See https://llvm.org/LICENSE.txt for license information.      *|
|* SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception                    *|
|*                                                                            *|
\*===----------------------------------------------------------------------===*/

#include "hlc_rts.h"
#include "gc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void hlc_rts_init(void) { hlc_gc_init(); }

void hlc_rts_shutdown(void) { hlc_gc_shutdown(); }

void *hlc_alloc(int64_t Size) { return hlc_gc_alloc((size_t)Size); }

void hlc_putStrLn(const char *Str) {
  if (Str)
    puts(Str);
  else
    puts("");
}

void hlc_putStr(const char *Str) {
  if (Str)
    fputs(Str, stdout);
}

void hlc_print_int(int64_t Val) { printf("%lld\n", (long long)Val); }

void hlc_print_double(double Val) { printf("%g\n", Val); }

void hlc_error(const char *Msg) {
  fprintf(stderr, "hlc: error: %s\n", Msg ? Msg : "(unknown)");
  exit(1);
}

char *hlc_alloc_string(const char *Src) {
  if (!Src)
    Src = "";
  size_t Len = strlen(Src);
  char *Dst = (char *)hlc_gc_alloc(Len + 1);
  memcpy(Dst, Src, Len + 1);
  return Dst;
}

char *hlc_show_int(int64_t Val) {
  char Buf[32];
  snprintf(Buf, sizeof(Buf), "%lld", (long long)Val);
  return hlc_alloc_string(Buf);
}

char *hlc_string_append(const char *A, const char *B) {
  if (!A)
    A = "";
  if (!B)
    B = "";
  size_t La = strlen(A);
  size_t Lb = strlen(B);
  char *Dst = (char *)hlc_gc_alloc(La + Lb + 1);
  memcpy(Dst, A, La);
  memcpy(Dst + La, B, Lb + 1);
  return Dst;
}

int64_t hlc_string_eq(const char *A, const char *B) {
  if (!A || !B)
    return A == B ? 1 : 0;
  return strcmp(A, B) == 0 ? 1 : 0;
}
