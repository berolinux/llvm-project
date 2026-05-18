//===-- Helper shared library that uses libc ---------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This shared library is used by shared_lib_test to verify that both the
// main application and a shared library can independently use LLVM libc
// functions (string ops, memory allocation, stdio) without conflicts.
//
//===----------------------------------------------------------------------===//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Exported function that uses various libc features.
extern "C" int helper_compute(const char *input, char *output, size_t outlen) {
  if (!input || !output || outlen == 0)
    return -1;

  // Use libc string functions.
  size_t inlen = strlen(input);

  // Use libc memory allocation.
  char *temp = (char *)malloc(inlen + 32);
  if (!temp)
    return -1;

  // Use libc string formatting.
  snprintf(temp, inlen + 32, "processed(%s)", input);

  // Copy result to output.
  size_t templen = strlen(temp);
  if (templen >= outlen) {
    free(temp);
    return -1;
  }
  memcpy(output, temp, templen + 1);
  free(temp);

  return 0;
}

// Exported function that allocates and returns a string.
extern "C" char *helper_greet(const char *name) {
  size_t namelen = strlen(name);
  char *result = (char *)malloc(namelen + 20);
  if (!result)
    return NULL;
  snprintf(result, namelen + 20, "Hello, %s!", name);
  return result;
}

// Exported function to free a string returned by helper_greet.
extern "C" void helper_free(void *ptr) { free(ptr); }

// Constructor/destructor to verify init/fini arrays work.
static int init_count = 0;

__attribute__((constructor)) static void helper_init() {
  init_count++;
  // Cannot use printf here as it may not be safe during loading.
}

extern "C" int helper_get_init_count() { return init_count; }