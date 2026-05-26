//===-- Utilities for parsing /etc/passwd and /etc/group ---------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_PASSWD_UTILS_H
#define LLVM_LIBC_SRC___SUPPORT_PASSWD_UTILS_H

#include "src/__support/macros/config.h"
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <pwd.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

namespace LIBC_NAMESPACE_DECL {
namespace passwd_utils {

// Thread-local state for the getpwent() enumeration.
struct PwEntState {
  int fd = -1;
  char *buf = nullptr;
  size_t buf_size = 0;
  size_t buf_used = 0;
  struct passwd pw;
};

struct GrEntState {
  int fd = -1;
  char *buf = nullptr;
  size_t buf_size = 0;
  size_t buf_used = 0;
  struct group gr;
  char **members = nullptr;
  size_t members_cap = 0;
};

// Parse an unsigned integer from a string, advancing the pointer.
inline unsigned parse_uint(const char *&s) {
  unsigned x = 0;
  while (*s >= '0' && *s <= '9') {
    x = 10 * x + static_cast<unsigned>(*s - '0');
    ++s;
  }
  return x;
}

// Read a line from an fd into a buffer, returns length or -1 on error/EOF.
// The buffer is reallocated as needed.
inline ssize_t read_line(int fd, char **buf, size_t *buf_size,
                         size_t *buf_used) {
  if (!*buf) {
    *buf_size = 256;
    *buf = static_cast<char *>(malloc(*buf_size));
    if (!*buf)
      return -1;
    *buf_used = 0;
  }

  size_t pos = 0;
  for (;;) {
    // Check if we have a newline in the buffer already.
    for (size_t i = 0; i < *buf_used; ++i) {
      if ((*buf)[i] == '\n') {
        (*buf)[i] = '\0';
        ssize_t len = static_cast<ssize_t>(i);
        // Shift remaining data.
        size_t remaining = *buf_used - i - 1;
        if (remaining > 0)
          memmove(*buf, *buf + i + 1, remaining);
        *buf_used = remaining;
        return len;
      }
    }

    // Need to read more data.
    if (*buf_used >= *buf_size) {
      size_t new_size = *buf_size * 2;
      char *new_buf = static_cast<char *>(realloc(*buf, new_size));
      if (!new_buf)
        return -1;
      *buf = new_buf;
      *buf_size = new_size;
    }

    ssize_t n = read(fd, *buf + *buf_used, *buf_size - *buf_used);
    if (n <= 0) {
      if (*buf_used > 0) {
        // Return the last line without newline.
        (*buf)[*buf_used] = '\0';
        ssize_t len = static_cast<ssize_t>(*buf_used);
        *buf_used = 0;
        return len;
      }
      return -1;
    }
    *buf_used += static_cast<size_t>(n);
  }
}

// Parse a passwd line into a struct passwd. The line is modified in place.
// Format: name:passwd:uid:gid:gecos:dir:shell
inline bool parse_passwd_line(char *line, struct passwd *pw) {
  char *s = line;

  pw->pw_name = s;
  s = strchr(s, ':');
  if (!s)
    return false;
  *s++ = '\0';

  pw->pw_passwd = s;
  s = strchr(s, ':');
  if (!s)
    return false;
  *s++ = '\0';

  const char *uid_str = s;
  pw->pw_uid = static_cast<uid_t>(parse_uint(uid_str));
  if (*uid_str != ':')
    return false;
  s = const_cast<char *>(uid_str + 1);

  const char *gid_str = s;
  pw->pw_gid = static_cast<gid_t>(parse_uint(gid_str));
  if (*gid_str != ':')
    return false;
  s = const_cast<char *>(gid_str + 1);

  pw->pw_gecos = s;
  s = strchr(s, ':');
  if (!s)
    return false;
  *s++ = '\0';

  pw->pw_dir = s;
  s = strchr(s, ':');
  if (!s)
    return false;
  *s++ = '\0';

  pw->pw_shell = s;
  return true;
}

// Parse a group line into a struct group. The line is modified in place.
// Format: name:passwd:gid:mem1,mem2,...
// members_buf and members_cap are used to store the member list.
inline bool parse_group_line(char *line, struct group *gr, char ***members_buf,
                             size_t *members_cap) {
  char *s = line;

  gr->gr_name = s;
  s = strchr(s, ':');
  if (!s)
    return false;
  *s++ = '\0';

  gr->gr_passwd = s;
  s = strchr(s, ':');
  if (!s)
    return false;
  *s++ = '\0';

  const char *gid_str = s;
  gr->gr_gid = static_cast<gid_t>(parse_uint(gid_str));
  if (*gid_str != ':')
    return false;
  s = const_cast<char *>(gid_str + 1);

  // Parse member list.
  size_t count = 0;
  if (*s) {
    char *mem = s;
    for (;;) {
      if (count + 2 > *members_cap) {
        size_t new_cap = *members_cap ? *members_cap * 2 : 8;
        char **new_buf =
            static_cast<char **>(realloc(*members_buf, new_cap * sizeof(char *)));
        if (!new_buf)
          return false;
        *members_buf = new_buf;
        *members_cap = new_cap;
      }
      char *comma = strchr(mem, ',');
      (*members_buf)[count++] = mem;
      if (!comma)
        break;
      *comma = '\0';
      mem = comma + 1;
    }
  }
  if (count + 1 > *members_cap) {
    size_t new_cap = count + 1;
    char **new_buf =
        static_cast<char **>(realloc(*members_buf, new_cap * sizeof(char *)));
    if (!new_buf)
      return false;
    *members_buf = new_buf;
    *members_cap = new_cap;
  }
  (*members_buf)[count] = nullptr;
  gr->gr_mem = *members_buf;
  return true;
}

// Search /etc/passwd for a matching entry.
inline int find_passwd(const char *name, uid_t uid, struct passwd *pw,
                       char **buf, size_t *buf_size, struct passwd **result) {
  *result = nullptr;
  int fd = open("/etc/passwd", O_RDONLY | O_CLOEXEC);
  if (fd < 0)
    return errno;

  char *line_buf = nullptr;
  size_t line_size = 0;
  size_t line_used = 0;

  while (read_line(fd, &line_buf, &line_size, &line_used) >= 0) {
    // Make a copy of the line for parsing.
    size_t len = strlen(line_buf);
    if (len + 1 > *buf_size) {
      char *new_buf = static_cast<char *>(realloc(*buf, len + 1));
      if (!new_buf) {
        free(line_buf);
        close(fd);
        return ENOMEM;
      }
      *buf = new_buf;
      *buf_size = len + 1;
    }
    memcpy(*buf, line_buf, len + 1);

    if (parse_passwd_line(*buf, pw)) {
      if ((name && strcmp(name, pw->pw_name) == 0) ||
          (!name && pw->pw_uid == uid)) {
        *result = pw;
        break;
      }
    }
  }

  free(line_buf);
  close(fd);
  return 0;
}

// Search /etc/group for a matching entry.
inline int find_group(const char *name, gid_t gid, struct group *gr,
                      char **buf, size_t *buf_size, char ***members,
                      size_t *members_cap, struct group **result) {
  *result = nullptr;
  int fd = open("/etc/group", O_RDONLY | O_CLOEXEC);
  if (fd < 0)
    return errno;

  char *line_buf = nullptr;
  size_t line_size = 0;
  size_t line_used = 0;

  while (read_line(fd, &line_buf, &line_size, &line_used) >= 0) {
    size_t len = strlen(line_buf);
    if (len + 1 > *buf_size) {
      char *new_buf = static_cast<char *>(realloc(*buf, len + 1));
      if (!new_buf) {
        free(line_buf);
        close(fd);
        return ENOMEM;
      }
      *buf = new_buf;
      *buf_size = len + 1;
    }
    memcpy(*buf, line_buf, len + 1);

    if (parse_group_line(*buf, gr, members, members_cap)) {
      if ((name && strcmp(name, gr->gr_name) == 0) ||
          (!name && gr->gr_gid == gid)) {
        *result = gr;
        break;
      }
    }
  }

  free(line_buf);
  close(fd);
  return 0;
}

} // namespace passwd_utils
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_PASSWD_UTILS_H