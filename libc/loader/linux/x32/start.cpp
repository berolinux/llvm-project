//===-- Dynamic linker entry point for x32 -----------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// x32 uses the same assembly as x86_64 but with ILP32 pointers.
__asm__(".text\n"
        ".global _dlstart\n"
        ".type _dlstart,%function\n"
        "_dlstart:\n"
        "  xor %rbp,%rbp\n"
        "  mov %rsp,%rdi\n"
        ".weak _DYNAMIC\n"
        ".hidden _DYNAMIC\n"
        "  lea _DYNAMIC(%rip),%rsi\n"
        "  andq $-16,%rsp\n"
        "  call _dlstart_c\n");