//===-- Dynamic linker entry point for aarch64 ------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

__asm__(".text\n"
        ".global _dlstart\n"
        ".type _dlstart,%function\n"
        "_dlstart:\n"
        "  mov x29, #0\n"
        "  mov x30, #0\n"
        "  mov x0, sp\n"
        ".weak _DYNAMIC\n"
        ".hidden _DYNAMIC\n"
        "  adrp x1, _DYNAMIC\n"
        "  add x1, x1, #:lo12:_DYNAMIC\n"
        "  and sp, x0, #-16\n"
        "  b _dlstart_c\n");