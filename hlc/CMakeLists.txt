cmake_minimum_required(VERSION 3.20.0)
set(LLVM_SUBPROJECT_TITLE "HLC")

if(NOT DEFINED LLVM_COMMON_CMAKE_UTILS)
  set(LLVM_COMMON_CMAKE_UTILS ${CMAKE_CURRENT_SOURCE_DIR}/../cmake)
endif()
include(${LLVM_COMMON_CMAKE_UTILS}/Modules/CMakePolicy.cmake
  NO_POLICY_SCOPE)

set(CMAKE_BUILD_WITH_INSTALL_NAME_DIR ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED TRUE)
set(CMAKE_CXX_EXTENSIONS OFF)

set(HLC_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR})

if (CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  message("Building HLC as a standalone project.")
  project(HLC)
  set(HLC_STANDALONE_BUILD ON)
else()
  set(HLC_STANDALONE_BUILD OFF)
endif()

include(GNUInstallDirs)

if (HLC_STANDALONE_BUILD)
  set(HLC_BINARY_DIR ${CMAKE_CURRENT_BINARY_DIR})
  set(CMAKE_INCLUDE_CURRENT_DIR ON)

  find_package(LLVM REQUIRED CONFIG)
  list(APPEND CMAKE_MODULE_PATH ${LLVM_CMAKE_DIR})
  include(AddLLVM)
  include(HandleLLVMOptions)

  include_directories(SYSTEM ${LLVM_INCLUDE_DIRS})
  add_definitions(${LLVM_DEFINITIONS})
  link_directories(${LLVM_LIBRARY_DIR})

  set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
  set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
  set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
else()
  set(HLC_BINARY_DIR ${CMAKE_CURRENT_BINARY_DIR})
endif()

set(HLC_INCLUDE_DIR ${HLC_BINARY_DIR}/include)

include_directories(BEFORE
  ${HLC_BINARY_DIR}/include
  ${HLC_SOURCE_DIR}/include)

set(PACKAGE_VERSION "${LLVM_PACKAGE_VERSION}")

if (NOT DEFINED HLC_VERSION_MAJOR)
  set(HLC_VERSION_MAJOR ${LLVM_VERSION_MAJOR})
endif()
if (NOT DEFINED HLC_VERSION_MINOR)
  set(HLC_VERSION_MINOR ${LLVM_VERSION_MINOR})
endif()
if (NOT DEFINED HLC_VERSION_PATCHLEVEL)
  set(HLC_VERSION_PATCHLEVEL ${LLVM_VERSION_PATCH})
endif()
set(HLC_VERSION "${HLC_VERSION_MAJOR}.${HLC_VERSION_MINOR}.${HLC_VERSION_PATCHLEVEL}")
message(STATUS "HLC version: ${HLC_VERSION}")

function(add_hlc_library name)
  set(srcs ${ARGN})
  llvm_add_library(${name} ${srcs})
  set_target_properties(${name} PROPERTIES FOLDER "HLC/Libraries")
endfunction()

macro(add_hlc_executable name)
  add_llvm_executable(${name} ${ARGN})
endmacro()

macro(add_hlc_tool name)
  add_hlc_executable(${name} ${ARGN})
  install(TARGETS ${name}
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
    COMPONENT ${name})
endmacro()

add_subdirectory(lib)
add_subdirectory(tools)
add_subdirectory(runtime)
