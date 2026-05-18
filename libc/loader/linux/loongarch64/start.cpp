//===-- Dynamic linker entry point for LoongArch64 ---------------*- C++ -*-===//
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
        "  move $a0, $sp\n"
        ".weak _DYNAMIC\n"
        ".hidden _DYNAMIC\n"
        "  la.local $a1, _DYNAMIC\n"
        "  bstrins.d $sp, $zero, 3, 0\n"
        "  b _dlstart_c\n");