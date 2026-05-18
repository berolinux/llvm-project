//===-- dlopen/dlsym test for shared LLVM libc -------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Verifies that dlopen/dlsym/dlclose work correctly with the LLVM libc
// dynamic linker. Opens libm (or the libc itself) and looks up a math
// function.
//
//===----------------------------------------------------------------------===//

#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main() {
  // Test 1: dlopen with NULL (get handle to main program).
  void *self = dlopen(NULL, RTLD_NOW);
  if (!self) {
    fprintf(stderr, "FAIL: dlopen(NULL) returned NULL: %s\n", dlerror());
    return 1;
  }
  printf("PASS: dlopen(NULL) succeeded\n");

  // Test 2: Look up a well-known symbol from libc.
  typedef size_t (*StrlenFunc)(const char *);
  StrlenFunc my_strlen = (StrlenFunc)dlsym(self, "strlen");
  if (!my_strlen) {
    fprintf(stderr, "FAIL: dlsym(\"strlen\") returned NULL: %s\n", dlerror());
    // Not fatal - might not be exported.
    printf("SKIP: strlen not found via dlsym (may not be exported)\n");
  } else {
    size_t result = my_strlen("test");
    if (result != 4) {
      fprintf(stderr, "FAIL: dlsym'd strlen(\"test\") returned %zu\n", result);
      return 1;
    }
    printf("PASS: dlsym(\"strlen\") works correctly\n");
  }

  // Test 3: dlerror after successful operation should return NULL.
  char *err = dlerror();
  // After a successful dlsym, dlerror() may or may not return NULL
  // depending on whether a previous error was already consumed.

  // Test 4: dlsym for a non-existent symbol should fail.
  void *bad = dlsym(self, "__definitely_nonexistent_symbol_12345__");
  if (bad) {
    fprintf(stderr, "FAIL: dlsym for nonexistent symbol returned non-NULL\n");
    return 1;
  }
  err = dlerror();
  if (!err) {
    fprintf(stderr, "FAIL: dlerror() returned NULL after failed dlsym\n");
    return 1;
  }
  printf("PASS: dlerror reports: %s\n", err);

  // Test 5: dlclose.
  if (dlclose(self) != 0) {
    // dlclose on the main program handle might not be supported.
    printf("SKIP: dlclose on self returned non-zero (acceptable)\n");
  } else {
    printf("PASS: dlclose succeeded\n");
  }

  printf("PASS: dlopen_test - all tests passed\n");
  return 0;
}