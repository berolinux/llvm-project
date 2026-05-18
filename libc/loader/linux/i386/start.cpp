//===-- Dynamic linker entry point for i386 ----------------------*- C++ -*-===//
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
        "  xor %ebp,%ebp\n"
        "  mov %esp,%eax\n"
        "  and $-16,%esp\n"
        "  push %eax\n"
        "  push %eax\n"
        "  call 1f\n"
        "1: addl $_DYNAMIC-1b,(%esp)\n"
        "  mov 4(%esp),%eax\n"
        "  push %eax\n"
        "  call _dlstart_c\n");