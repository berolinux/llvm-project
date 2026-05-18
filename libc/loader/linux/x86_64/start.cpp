//===-- Dynamic linker entry point for x86_64 -------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This provides the _dlstart entry point for the dynamic linker on x86_64.
// When libc.so is invoked as the dynamic linker (via PT_INTERP), execution
// begins here. The function sets up initial register state and calls
// dlStartC() which performs self-relocation.
//
// Inspired by musl's crt_arch.h for x86_64.
//
//===----------------------------------------------------------------------===//

// The entry point assembly. The kernel passes:
//   - %rsp -> argc, argv, envp, auxv on the stack
// We pass %rsp as the first argument and _DYNAMIC address as the second.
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