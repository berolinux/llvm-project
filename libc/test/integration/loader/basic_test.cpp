//===-- Basic test for shared LLVM libc --------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Verifies that basic C library functions work when dynamically linked
// against LLVM libc. Tests string operations, memory operations, and
// stdio output.
//
//===----------------------------------------------------------------------===//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main() {
  // Test 1: String operations.
  const char *hello = "Hello, LLVM libc!";
  size_t len = strlen(hello);
  if (len != 17) {
    fprintf(stderr, "FAIL: strlen returned %zu, expected 17\n", len);
    return 1;
  }

  // Test 2: Memory operations.
  char buf[64];
  memset(buf, 0, sizeof(buf));
  memcpy(buf, hello, len + 1);
  if (strcmp(buf, hello) != 0) {
    fprintf(stderr, "FAIL: memcpy/strcmp mismatch\n");
    return 1;
  }

  // Test 3: String search.
  char *found = strstr(buf, "LLVM");
  if (!found || found != buf + 7) {
    fprintf(stderr, "FAIL: strstr did not find 'LLVM'\n");
    return 1;
  }

  // Test 4: Memory allocation.
  char *dynamic = (char *)malloc(128);
  if (!dynamic) {
    fprintf(stderr, "FAIL: malloc returned NULL\n");
    return 1;
  }
  snprintf(dynamic, 128, "Dynamic allocation works: %d", 42);
  if (strlen(dynamic) == 0) {
    fprintf(stderr, "FAIL: snprintf produced empty string\n");
    free(dynamic);
    return 1;
  }
  free(dynamic);

  // Test 5: stdio output.
  printf("PASS: basic_test - all %d tests passed\n", 5);
  return 0;
}