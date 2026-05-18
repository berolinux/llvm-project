//===-- Shared library interop test for LLVM libc ---------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Verifies that an application and a shared library can both independently
// use LLVM libc as their C library. The application calls functions in
// test_helper_lib.so, which itself uses LLVM libc functions (malloc, strlen,
// snprintf, etc.). This tests the critical case of multiple shared objects
// all depending on the same libc.so.
//
//===----------------------------------------------------------------------===//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Functions provided by the helper shared library.
extern "C" {
int helper_compute(const char *input, char *output, size_t outlen);
char *helper_greet(const char *name);
void helper_free(void *ptr);
int helper_get_init_count();
}

int main() {
  int failures = 0;

  // Test 1: Verify the helper library's constructor ran.
  int init_count = helper_get_init_count();
  if (init_count != 1) {
    fprintf(stderr, "FAIL: helper_get_init_count() = %d, expected 1\n",
            init_count);
    failures++;
  } else {
    printf("PASS: helper library constructor ran (init_count=%d)\n",
           init_count);
  }

  // Test 2: Call helper_compute which uses libc internally.
  char output[256];
  int rc = helper_compute("test_input", output, sizeof(output));
  if (rc != 0) {
    fprintf(stderr, "FAIL: helper_compute returned %d\n", rc);
    failures++;
  } else if (strcmp(output, "processed(test_input)") != 0) {
    fprintf(stderr, "FAIL: helper_compute output = \"%s\"\n", output);
    failures++;
  } else {
    printf("PASS: helper_compute(\"%s\") = \"%s\"\n", "test_input", output);
  }

  // Test 3: Call helper_greet which mallocs inside the .so.
  char *greeting = helper_greet("LLVM");
  if (!greeting) {
    fprintf(stderr, "FAIL: helper_greet returned NULL\n");
    failures++;
  } else if (strcmp(greeting, "Hello, LLVM!") != 0) {
    fprintf(stderr, "FAIL: helper_greet output = \"%s\"\n", greeting);
    failures++;
  } else {
    printf("PASS: helper_greet(\"LLVM\") = \"%s\"\n", greeting);
  }
  // Free memory allocated in the shared library using libc from the
  // application side. This works because both share the same libc.so.
  if (greeting)
    helper_free(greeting);

  // Test 4: Use libc directly from the application side too, verifying
  // no conflicts with the shared library's use of libc.
  char *app_buf = (char *)malloc(64);
  if (!app_buf) {
    fprintf(stderr, "FAIL: malloc from app side returned NULL\n");
    failures++;
  } else {
    snprintf(app_buf, 64, "app-side allocation: %d", 42);
    if (strlen(app_buf) == 0) {
      fprintf(stderr, "FAIL: snprintf from app side produced empty string\n");
      failures++;
    } else {
      printf("PASS: app-side libc works: \"%s\"\n", app_buf);
    }
    free(app_buf);
  }

  // Test 5: Mixed usage - call helper after using libc locally.
  rc = helper_compute("after_local_use", output, sizeof(output));
  if (rc != 0 || strcmp(output, "processed(after_local_use)") != 0) {
    fprintf(stderr, "FAIL: helper_compute after local libc use\n");
    failures++;
  } else {
    printf("PASS: interleaved app/library libc usage works\n");
  }

  if (failures == 0) {
    printf("PASS: shared_lib_test - all tests passed\n");
  } else {
    fprintf(stderr, "FAIL: shared_lib_test - %d test(s) failed\n", failures);
  }
  return failures;
}