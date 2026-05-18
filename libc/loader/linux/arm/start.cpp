//===-- Dynamic linker entry point for ARM -----------------------*- C++ -*-===//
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
        "  mov fp, #0\n"
        "  mov lr, #0\n"
        "  mov r0, sp\n"
        ".weak _DYNAMIC\n"
        ".hidden _DYNAMIC\n"
        "  ldr r1, 1f\n"
        "2: add r1, pc, r1\n"
        "  bl _dlstart_c\n"
        ".align 2\n"
        "1: .word _DYNAMIC-2b\n");