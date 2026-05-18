//===-- PIC _start for dynamically linked x86_64 executables ----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This is Scrt1 - the startup object for position-independent dynamically
// linked executables. Unlike the static crt1, this calls
// __libc_start_main which may reside in a shared library.
//
//===----------------------------------------------------------------------===//

extern "C" {

int main(int argc, char **argv, char **envp);

// __libc_start_main is provided by the shared libc (libc.so).
// It handles TLS initialization, calling constructors/destructors,
// and invoking main().
int __libc_start_main(int (*main_func)(int, char **, char **), int argc,
                      char **argv);

[[noreturn]] void _start() {
  // The x86_64 ABI specifies that the stack pointer at process entry points
  // to argc. argv follows at sp+8.
  // The frame pointer was pushed by the compiler prologue, so we skip it.
  long *sp =
      reinterpret_cast<long *>(__builtin_frame_address(0)) + 1;
  int argc = static_cast<int>(*sp);
  char **argv = reinterpret_cast<char **>(sp + 1);

  // Align the stack to 16 bytes as required by the x86_64 ABI.
  asm volatile("andq $0xfffffffffffffff0, %%rsp\n\t"
               "andq $0xfffffffffffffff0, %%rbp\n\t" ::: "memory");

  __libc_start_main(main, argc, argv);
  __builtin_unreachable();
}

} // extern "C"