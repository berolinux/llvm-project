# The HLC runtime is compiled as a static C library that gets linked
# into every compiled Haskell program.
add_library(hlc_rts STATIC
  hlc_rts.c
  gc.c
)

target_include_directories(hlc_rts PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(hlc_rts PROPERTIES FOLDER "HLC/Runtime")

install(TARGETS hlc_rts
  ARCHIVE DESTINATION lib
  COMPONENT hlc-runtime)

install(FILES hlc_rts.h gc.h
  DESTINATION include/hlc/runtime
  COMPONENT hlc-runtime)
