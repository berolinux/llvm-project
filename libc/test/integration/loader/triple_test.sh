#!/bin/bash
# ===----------------------------------------------------------------------===
# Test that clang produces correct dynamic linker paths for linux-llvm targets.
#
# Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
# ===----------------------------------------------------------------------===

set -e

CLANG="${CLANG:-clang}"
PASS=0
FAIL=0

check_ldso() {
  local triple="$1"
  local expected="$2"
  local actual

  actual=$("$CLANG" -### --target="$triple" -x c /dev/null 2>&1 | \
           grep -o '"[^"]*ld-llvm[^"]*"' | tr -d '"' || true)

  if [ -z "$actual" ]; then
    echo "FAIL: $triple - no ld-llvm dynamic linker found in clang output"
    FAIL=$((FAIL + 1))
    return
  fi

  if echo "$actual" | grep -q "$expected"; then
    echo "PASS: $triple -> $expected"
    PASS=$((PASS + 1))
  else
    echo "FAIL: $triple -> got '$actual', expected to contain '$expected'"
    FAIL=$((FAIL + 1))
  fi
}

echo "=== Testing clang dynamic linker paths for linux-llvm targets ==="

check_ldso "x86_64-linux-llvm"        "ld-llvm-x86_64.so.1"
check_ldso "i686-linux-llvm"          "ld-llvm-i386.so.1"
check_ldso "aarch64-linux-llvm"       "ld-llvm-aarch64.so.1"
check_ldso "riscv64-linux-llvm"       "ld-llvm-riscv64.so.1"
check_ldso "armv7-linux-llvmeabihf"   "ld-llvm-armhf.so.1"
check_ldso "loongarch64-linux-llvm"   "ld-llvm-loongarch64.so.1"
check_ldso "powerpc64-linux-llvm"     "ld-llvm-powerpc64.so.1"
check_ldso "powerpc64le-linux-llvm"   "ld-llvm-powerpc64le.so.1"

echo ""
echo "=== Results: $PASS passed, $FAIL failed ==="

if [ "$FAIL" -gt 0 ]; then
  exit 1
fi
exit 0