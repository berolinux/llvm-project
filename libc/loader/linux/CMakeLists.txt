# ===----------------------------------------------------------------------===
# CMakeLists.txt for the LLVM libc dynamic linker (loader)
#
# This builds the dynamic linker components that are linked into libc.so.
# The dynamic linker is embedded in the C library (like musl) rather than
# being a separate binary (like glibc's ld-linux.so).
# ===----------------------------------------------------------------------===

if(NOT LLVM_LIBC_ENABLE_SHARED)
  return()
endif()

if(NOT LIBC_TARGET_OS_IS_LINUX)
  return()
endif()

# Determine the architecture-specific source directory.
if(LIBC_TARGET_ARCHITECTURE_IS_X86_64)
  set(LOADER_ARCH_DIR x86_64)
elseif(LIBC_TARGET_ARCHITECTURE_IS_AARCH64)
  set(LOADER_ARCH_DIR aarch64)
elseif(LIBC_TARGET_ARCHITECTURE_IS_ANY_RISCV)
  set(LOADER_ARCH_DIR riscv64)
elseif(LIBC_TARGET_ARCHITECTURE_IS_ARM)
  set(LOADER_ARCH_DIR arm)
elseif(LIBC_TARGET_ARCHITECTURE_IS_X86)
  set(LOADER_ARCH_DIR i386)
elseif(LIBC_TARGET_ARCHITECTURE_IS_POWERPC)
  set(LOADER_ARCH_DIR powerpc64)
else()
  message(WARNING "Dynamic linker: unsupported architecture ${LIBC_TARGET_ARCHITECTURE}")
  return()
endif()

set(LOADER_COMMON_COMPILE_OPTIONS
  -fPIC
  -ffreestanding
  -fno-stack-protector
  -fno-builtin
  -nostdinc
  -std=c11
  -I${CMAKE_CURRENT_SOURCE_DIR}
  -I${CMAKE_CURRENT_SOURCE_DIR}/${LOADER_ARCH_DIR}
  -I${LIBC_SOURCE_DIR}/include
  -I${LIBC_KERNEL_HEADERS}
)

# Stage 1: Self-relocation bootstrap.
# This must be compiled with special care - no PLT calls, no globals
# until after self-relocation.
add_library(llvm_libc_dlstart OBJECT
  dlstart.c
  ${LOADER_ARCH_DIR}/start.cpp
)
target_compile_options(llvm_libc_dlstart PRIVATE
  ${LOADER_COMMON_COMPILE_OPTIONS}
  -fno-plt
  -fvisibility=hidden
)
target_include_directories(llvm_libc_dlstart PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${LIBC_SOURCE_DIR}
  ${LIBC_KERNEL_HEADERS}
)

# Stage 2+3: Full dynamic linker.
add_library(llvm_libc_dynlink OBJECT
  dynlink.c
)
target_compile_options(llvm_libc_dynlink PRIVATE
  ${LOADER_COMMON_COMPILE_OPTIONS}
  -fvisibility=hidden
)
target_include_directories(llvm_libc_dynlink PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${LIBC_SOURCE_DIR}
  ${LIBC_KERNEL_HEADERS}
)

# Combined loader library that will be linked into libc.so.
add_library(llvm_libc_loader OBJECT
  $<TARGET_OBJECTS:llvm_libc_dlstart>
  $<TARGET_OBJECTS:llvm_libc_dynlink>
)
set_target_properties(llvm_libc_loader PROPERTIES
  LINKER_LANGUAGE C
)