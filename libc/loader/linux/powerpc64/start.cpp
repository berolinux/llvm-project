//===-- Dynamic linker entry point for powerpc64 -----------------*- C++ -*-===//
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
        "  mr 3, 1\n"          // r3 = sp (first argument)
        ".weak _DYNAMIC\n"
        ".hidden _DYNAMIC\n"
        "  addis 4, 2, _DYNAMIC@toc@ha\n"
        "  addi  4, 4, _DYNAMIC@toc@l\n"
        "  clrrdi 1, 1, 4\n"   // align sp to 16
        "  b _dlstart_c\n");