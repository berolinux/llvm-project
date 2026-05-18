set(libc_archive_targets "")
set(libc_archive_names "")
set(libc_archive_entrypoint_lists "")
if(LLVM_LIBC_FULL_BUILD)
  list(APPEND libc_archive_names c m mvec)
  list(APPEND libc_archive_targets libc libm libmvec)
  list(APPEND libc_archive_entrypoint_lists
       TARGET_LIBC_ENTRYPOINTS TARGET_LIBM_ENTRYPOINTS TARGET_LIBMVEC_ENTRYPOINTS)
else()
  list(APPEND libc_archive_names llvmlibc)
  list(APPEND libc_archive_targets libc)
  list(APPEND libc_archive_entrypoint_lists TARGET_LLVMLIBC_ENTRYPOINTS)
endif()

set(added_archive_targets "")
set(added_bitcode_targets "")
foreach(archive IN ZIP_LISTS
        libc_archive_names libc_archive_targets libc_archive_entrypoint_lists)
  if(NOT ${archive_2})
    # If an entrypoint list is missing, then skip adding targets for it.
    continue()
  endif()
  add_entrypoint_library(
    ${archive_1}
    DEPENDS
      ${${archive_2}}
  )
  set_target_properties(
    ${archive_1}
    PROPERTIES
      ARCHIVE_OUTPUT_NAME ${archive_0}
  )
  if(LLVM_LIBC_FULL_BUILD)
    target_link_libraries(${archive_1} PUBLIC libc-headers)
    if(TARGET libc-startup)
      add_dependencies(${archive_1} libc-startup)
    endif()
  endif()
  list(APPEND added_archive_targets ${archive_1})

  # Add the offloading version of the library for offloading languages. These
  # are installed in the standard search path separate from the other libraries.
  if(LIBC_TARGET_OS_IS_GPU)
    add_bitcode_entrypoint_library(
      ${archive_1}bitcode
      ${archive_1}
      DEPENDS
        ${${archive_2}}
    )
    set_target_properties(
      ${archive_1}bitcode
      PROPERTIES
        OUTPUT_NAME ${archive_1}.bc
    )
    list(APPEND added_bitcode_targets ${archive_1}bitcode)
  endif()
endforeach()

# Build shared libraries when enabled.
if(LLVM_LIBC_ENABLE_SHARED AND LLVM_LIBC_FULL_BUILD AND LIBC_TARGET_OS_IS_LINUX)
  # Create a version script that exports all standard C symbols and hides
  # internal __llvm_libc symbols.
  set(LIBC_VERSION_SCRIPT "${LIBC_BUILD_DIR}/libc_shared.map")
  file(WRITE ${LIBC_VERSION_SCRIPT} "{\n  global:\n")
  # Export standard C library, POSIX, and runtime symbols.
  # Internal symbols (prefixed with __llvm_libc) remain hidden.
  file(APPEND ${LIBC_VERSION_SCRIPT}
    "    /* Standard C / POSIX entrypoints */\n"
    "    *;\n"
    "  local:\n"
    "    __llvm_libc*;\n"
    "};\n"
  )

  # Collect all objects for the shared libc.
  set(shared_entrypoints "")
  foreach(ep_list TARGET_LIBC_ENTRYPOINTS TARGET_LIBM_ENTRYPOINTS)
    list(APPEND shared_entrypoints ${${ep_list}})
  endforeach()

  get_fq_deps_list(shared_fq_deps ${shared_entrypoints})
  get_all_object_file_deps(shared_all_deps "${shared_fq_deps}")

  set(shared_objects "")
  foreach(dep IN LISTS shared_all_deps)
    list(APPEND shared_objects $<$<STREQUAL:$<TARGET_NAME_IF_EXISTS:${dep}>,${dep}>:$<TARGET_OBJECTS:${dep}>>)
  endforeach()
  foreach(dep IN LISTS shared_fq_deps)
    get_target_property(dep_type ${dep} "TARGET_TYPE")
    if(${dep_type} STREQUAL ${ENTRYPOINT_OBJ_TARGET_TYPE})
      set(ep_target ${dep})
      get_target_property(is_alias ${ep_target} "IS_ALIAS")
      if(is_alias)
        get_target_property(aliasee ${ep_target} "DEPS")
        if(aliasee)
          set(ep_target ${aliasee})
        endif()
      endif()
      list(APPEND shared_objects $<$<STREQUAL:$<TARGET_NAME_IF_EXISTS:${ep_target}>,${ep_target}>:$<TARGET_OBJECTS:${ep_target}>>)
    endif()
  endforeach()

  add_library(c_shared SHARED ${shared_objects})
  set_target_properties(c_shared PROPERTIES
    OUTPUT_NAME "c"
    LIBRARY_OUTPUT_DIRECTORY ${LIBC_LIBRARY_DIR}
    VERSION 1.0.0
    SOVERSION 1
  )
  target_link_options(c_shared PRIVATE
    -nostdlib -nodefaultlibs
    -Wl,--version-script=${LIBC_VERSION_SCRIPT}
    -Wl,-z,relro,-z,now
  )
  # The dynamic linker entry point is added if the loader is built.
  if(TARGET llvm_libc_loader)
    target_link_libraries(c_shared PRIVATE llvm_libc_loader)
    target_link_options(c_shared PRIVATE -Wl,-e,_dlstart)
  endif()
  target_link_libraries(c_shared PRIVATE libc-headers)

  install(
    TARGETS c_shared
    LIBRARY DESTINATION ${LIBC_INSTALL_LIBRARY_DIR}
    COMPONENT libc
  )

  # Create the ld-llvm symlink target.
  if(LIBC_TARGET_ARCHITECTURE_IS_X86_64)
    set(LLVM_LDSO_NAME "ld-llvm-x86_64.so.1")
  elseif(LIBC_TARGET_ARCHITECTURE_IS_AARCH64)
    set(LLVM_LDSO_NAME "ld-llvm-aarch64.so.1")
  elseif(LIBC_TARGET_ARCHITECTURE_IS_ANY_RISCV)
    set(LLVM_LDSO_NAME "ld-llvm-riscv64.so.1")
  elseif(LIBC_TARGET_ARCHITECTURE_IS_ARM)
    set(LLVM_LDSO_NAME "ld-llvm-armhf.so.1")
  elseif(LIBC_TARGET_ARCHITECTURE_IS_POWERPC)
    set(LLVM_LDSO_NAME "ld-llvm-powerpc64.so.1")
  elseif(LIBC_TARGET_ARCHITECTURE_IS_X86)
    set(LLVM_LDSO_NAME "ld-llvm-i386.so.1")
  else()
    set(LLVM_LDSO_NAME "ld-llvm-unknown.so.1")
  endif()

  # Create a symlink from ld-llvm-<arch>.so.1 -> libc.so
  add_custom_command(TARGET c_shared POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E create_symlink
      $<TARGET_FILE_NAME:c_shared>
      ${LIBC_LIBRARY_DIR}/${LLVM_LDSO_NAME}
    COMMENT "Creating dynamic linker symlink ${LLVM_LDSO_NAME} -> libc.so"
  )
  install(FILES ${LIBC_LIBRARY_DIR}/${LLVM_LDSO_NAME}
    DESTINATION ${LIBC_INSTALL_LIBRARY_DIR}
    COMPONENT libc
  )
endif()

install(
  TARGETS ${added_archive_targets}
  ARCHIVE DESTINATION ${LIBC_INSTALL_LIBRARY_DIR}
  COMPONENT libc
)

foreach(file ${added_bitcode_targets})
  install(FILES $<TARGET_FILE:${file}>
          DESTINATION ${LIBC_INSTALL_LIBRARY_DIR}
          RENAME $<TARGET_PROPERTY:${file},OUTPUT_NAME>
          COMPONENT libc
  )
endforeach()

set(startup_target "")
if(LLVM_LIBC_FULL_BUILD AND NOT LIBC_TARGET_OS_IS_BAREMETAL)
  # For now we will disable libc-startup installation for baremetal. The
  # correct way to do it would be to make a hookable startup for baremetal
  # and install it as part of the libc installation.
  set(startup_target "libc-startup")
endif()

set(header_install_target "")
if(LLVM_LIBC_FULL_BUILD)
  set(header_install_target install-libc-headers)
endif()

add_custom_target(install-libc
                  DEPENDS ${added_archive_targets}
                          ${added_bitcode_targets}
                          ${startup_target}
                          ${header_install_target}
                  COMMAND "${CMAKE_COMMAND}"
                          -DCMAKE_INSTALL_COMPONENT=libc
                          -P "${CMAKE_BINARY_DIR}/cmake_install.cmake")
add_custom_target(install-libc-stripped
                  DEPENDS ${added_archive_targets}
                          ${added_bitcode_targets}
                          ${startup_target}
                          ${header_install_target}
                  COMMAND "${CMAKE_COMMAND}"
                          -DCMAKE_INSTALL_COMPONENT=libc
                          -DCMAKE_INSTALL_DO_STRIP=1
                          -P "${CMAKE_BINARY_DIR}/cmake_install.cmake")
