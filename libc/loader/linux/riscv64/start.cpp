//===-- Dynamic linker entry point for riscv64 ------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

__asm__(".section .sdata,\"aw\"\n"
        ".text\n"
        ".global _dlstart\n"
        ".type _dlstart,%function\n"
        "_dlstart:\n"
        ".weak __global_pointer$\n"
        ".hidden __global_pointer$\n"
        ".option push\n"
        ".option norelax\n"
        "  lla gp, __global_pointer$\n"
        ".option pop\n"
        "  mv a0, sp\n"
        ".weak _DYNAMIC\n"
        ".hidden _DYNAMIC\n"
        "  lla a1, _DYNAMIC\n"
        "  andi sp, sp, -16\n"
        "  tail _dlstart_c\n");