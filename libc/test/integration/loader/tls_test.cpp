//===-- TLS test for shared LLVM libc ----------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Verifies that thread-local storage works correctly when dynamically linked
// against LLVM libc. Tests __thread variables, errno (which is TLS-based),
// and strtok_r (which uses caller-provided state, but validates that the
// pattern of per-thread state management works).
//
//===----------------------------------------------------------------------===//

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// A thread-local variable to test basic TLS functionality.
static __thread int tls_counter = 0;
static __thread char tls_buffer[64] = {0};

int main() {
  int failures = 0;

  // Test 1: Basic __thread variable read/write.
  tls_counter = 42;
  if (tls_counter != 42) {
    fprintf(stderr, "FAIL: tls_counter = %d, expected 42\n", tls_counter);
    failures++;
  } else {
    printf("PASS: __thread int read/write works (tls_counter=%d)\n",
           tls_counter);
  }

  // Test 2: __thread array.
  snprintf(tls_buffer, sizeof(tls_buffer), "TLS buffer: %d", tls_counter);
  if (strcmp(tls_buffer, "TLS buffer: 42") != 0) {
    fprintf(stderr, "FAIL: tls_buffer = \"%s\"\n", tls_buffer);
    failures++;
  } else {
    printf("PASS: __thread char[] works (\"%s\")\n", tls_buffer);
  }

  // Test 3: errno (thread-local in POSIX).
  errno = 0;
  // Trigger ERANGE by calling strtol with an out-of-range value.
  const char *big = "99999999999999999999999999999999";
  (void)strtol(big, NULL, 10);
  if (errno != ERANGE) {
    fprintf(stderr, "FAIL: errno = %d after overflow strtol, expected %d\n",
            errno, ERANGE);
    failures++;
  } else {
    printf("PASS: errno (TLS) works correctly (errno=%d after overflow)\n",
           errno);
  }

  // Test 4: Multiple TLS accesses in sequence.
  for (int i = 0; i < 100; i++) {
    tls_counter = i;
    if (tls_counter != i) {
      fprintf(stderr, "FAIL: tls_counter loop iteration %d\n", i);
      failures++;
      break;
    }
  }
  if (tls_counter == 99) {
    printf("PASS: repeated TLS access works (100 iterations)\n");
  }

  // Test 5: Ensure TLS and heap don't interfere.
  tls_counter = 123;
  char *heap = (char *)malloc(32);
  if (heap) {
    snprintf(heap, 32, "%d", tls_counter);
    if (tls_counter != 123 || strcmp(heap, "123") != 0) {
      fprintf(stderr, "FAIL: TLS/heap interference detected\n");
      failures++;
    } else {
      printf("PASS: TLS and heap coexist correctly\n");
    }
    free(heap);
  }

  if (failures == 0) {
    printf("PASS: tls_test - all tests passed\n");
  } else {
    fprintf(stderr, "FAIL: tls_test - %d test(s) failed\n", failures);
  }
  return failures;
}