//===-- Implementation of __libc_start_main for shared libc -----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This provides __libc_start_main, the entry point called by Scrt1.o (the
// PIC startup object for dynamically linked executables). It is responsible
// for initializing TLS, running init/fini array callbacks, and calling main().
//
// This function is exported from libc.so and called via PLT from the
// dynamically linked executable's _start (Scrt1.o).
//
//===----------------------------------------------------------------------===//

#include "config/linux/app.h"
#include "hdr/elf_proxy.h"
#include "hdr/link_macros.h"
#include "src/__support/OSUtil/linux/auxv.h"
#include "src/__support/OSUtil/syscall.h"
#include "src/__support/macros/config.h"
#include "src/__support/threads/thread.h"
#include "src/stdlib/atexit.h"
#include "src/stdlib/exit.h"
#include "src/unistd/environ.h"

#include <sys/syscall.h>

namespace LIBC_NAMESPACE_DECL {

// Provided by the linker.
extern "C" {
extern uintptr_t __preinit_array_start[];
extern uintptr_t __preinit_array_end[];
extern uintptr_t __init_array_start[];
extern uintptr_t __init_array_end[];
extern uintptr_t __fini_array_start[];
extern uintptr_t __fini_array_end[];
}

using InitCallback = void(int, char **, char **);
using FiniCallback = void(void);

static void call_init_array_callbacks(int argc, char **argv, char **envp) {
  size_t preinit_array_size = __preinit_array_end - __preinit_array_start;
  for (size_t i = 0; i < preinit_array_size; ++i)
    reinterpret_cast<InitCallback *>(__preinit_array_start[i])(argc, argv,
                                                                envp);
  size_t init_array_size = __init_array_end - __init_array_start;
  for (size_t i = 0; i < init_array_size; ++i)
    reinterpret_cast<InitCallback *>(__init_array_start[i])(argc, argv, envp);
}

static void call_fini_array_callbacks() {
  size_t fini_array_size = __fini_array_end - __fini_array_start;
  for (size_t i = fini_array_size; i > 0; --i)
    reinterpret_cast<FiniCallback *>(__fini_array_start[i - 1])();
}

static ThreadAttributes main_thread_attrib;

} // namespace LIBC_NAMESPACE_DECL

extern "C" {

/// The main entry point for dynamically linked executables.
/// Called from Scrt1.o's _start function.
int __libc_start_main(int (*main_func)(int, char **, char **), int argc,
                      char **argv) {
  using namespace LIBC_NAMESPACE;

  auto tid = syscall_impl<long>(SYS_gettid);
  if (tid <= 0)
    syscall_impl<long>(SYS_exit, 1);
  main_thread_attrib.tid = static_cast<int>(tid);

  // Set up environment pointer.
  char **envp = argv + argc + 1;
  environ = envp;

  // Find end of environment to locate auxv.
  char **env_end = envp;
  while (*env_end)
    ++env_end;

  // Initialize auxiliary vector.
  auxv::Vector::initialize_unsafe(
      reinterpret_cast<const auxv::Entry *>(env_end + 1));

  self.attrib = &main_thread_attrib;
  main_thread_attrib.atexit_callback_mgr =
      internal::get_thread_atexit_callback_mgr();

  // Register fini array callbacks to run after other atexit callbacks.
  atexit(&call_fini_array_callbacks);

  call_init_array_callbacks(argc, argv, envp);

  int retval = main_func(argc, argv, envp);

  exit(retval);
  __builtin_unreachable();
}

} // extern "C"