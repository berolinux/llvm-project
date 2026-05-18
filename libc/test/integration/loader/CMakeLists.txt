# ===----------------------------------------------------------------------===
# Integration tests for the LLVM libc shared library and dynamic linker.
#
# These tests verify that:
# 1. A simple executable works with the shared libc
# 2. dlopen/dlsym work correctly
# 3. An application and a shared library can both use libc.so
# 4. Triple-based target selection works in clang
# ===----------------------------------------------------------------------===

if(NOT LLVM_LIBC_ENABLE_SHARED OR NOT LIBC_TARGET_OS_IS_LINUX)
  return()
endif()

# Test 1: Basic functionality test - verifies libc symbols are available
add_executable(loader_basic_test basic_test.cpp)
target_compile_options(loader_basic_test PRIVATE -fPIC)
set_target_properties(loader_basic_test PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)

# Test 2: dlopen test - verifies runtime loading works
add_executable(loader_dlopen_test dlopen_test.cpp)
target_compile_options(loader_dlopen_test PRIVATE -fPIC)
set_target_properties(loader_dlopen_test PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)

# Test 3: Shared library that uses libc
add_library(test_helper_lib SHARED helper_lib.cpp)
target_compile_options(test_helper_lib PRIVATE -fPIC)
set_target_properties(test_helper_lib PROPERTIES
  LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)

# Test 4: Application using both libc and a helper .so that also uses libc
add_executable(loader_shared_lib_test shared_lib_test.cpp)
target_compile_options(loader_shared_lib_test PRIVATE -fPIC)
target_link_libraries(loader_shared_lib_test PRIVATE test_helper_lib)
set_target_properties(loader_shared_lib_test PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)

# Test 5: TLS test
add_executable(loader_tls_test tls_test.cpp)
target_compile_options(loader_tls_test PRIVATE -fPIC)
set_target_properties(loader_tls_test PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)