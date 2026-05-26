add_entrypoint_object(
  fts_open
  SRCS
    fts_impl.cpp
  HDRS
    fts_open.h
    fts_read.h
    fts_children.h
    fts_set.h
    fts_close.h
  DEPENDS
    libc.include.fts
    libc.src.__support.common
)

# The remaining fts functions are all in fts_impl.cpp,
# create aliases so CMake targets exist.
add_entrypoint_object(
  fts_read
  SRCS
    fts_impl.cpp
  HDRS
    fts_read.h
  DEPENDS
    libc.include.fts
    libc.src.__support.common
)

add_entrypoint_object(
  fts_children
  SRCS
    fts_impl.cpp
  HDRS
    fts_children.h
  DEPENDS
    libc.include.fts
    libc.src.__support.common
)

add_entrypoint_object(
  fts_set
  SRCS
    fts_impl.cpp
  HDRS
    fts_set.h
  DEPENDS
    libc.include.fts
    libc.src.__support.common
)

add_entrypoint_object(
  fts_close
  SRCS
    fts_impl.cpp
  HDRS
    fts_close.h
  DEPENDS
    libc.include.fts
    libc.src.__support.common
)