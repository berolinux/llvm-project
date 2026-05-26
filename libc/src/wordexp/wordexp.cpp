//===-- Implementation of wordexp -----------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Implementation of POSIX wordexp() and wordfree(). Uses /bin/sh to perform
// word expansion, similar to musl's approach. Rewritten in C++ with LLVM
// conventions.
//
//===----------------------------------------------------------------------===//

#include "wordexp.h"
#include "wordfree.h"
#include "src/__support/common.h"
#include "src/__support/macros/config.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <wordexp.h>

namespace LIBC_NAMESPACE_DECL {

namespace {

void reap(pid_t pid) {
  int status;
  while (waitpid(pid, &status, 0) < 0 && errno == EINTR)
    ;
}

// Read a NUL-delimited word from a file descriptor.
// Returns a malloc'd string, or nullptr on EOF/error.
char *read_word(int fd) {
  size_t cap = 64;
  size_t len = 0;
  char *buf = static_cast<char *>(malloc(cap));
  if (!buf)
    return nullptr;

  for (;;) {
    char c;
    ssize_t n = read(fd, &c, 1);
    if (n <= 0) {
      if (len > 0) {
        buf[len] = '\0';
        return buf;
      }
      free(buf);
      return nullptr;
    }
    if (c == '\0') {
      buf[len] = '\0';
      return buf;
    }
    if (len + 1 >= cap) {
      cap *= 2;
      char *newbuf = static_cast<char *>(realloc(buf, cap));
      if (!newbuf) {
        free(buf);
        return nullptr;
      }
      buf = newbuf;
    }
    buf[len++] = c;
  }
}

int do_wordexp(const char *s, wordexp_t *we, int flags) {
  if (flags & WRDE_REUSE)
    LIBC_NAMESPACE::wordfree(we);

  // WRDE_NOCMD: check for command substitution characters.
  if (flags & WRDE_NOCMD) {
    int sq = 0, dq = 0;
    size_t np = 0;
    for (size_t i = 0; s[i]; ++i) {
      switch (s[i]) {
      case '\\':
        if (!sq && !s[++i])
          return WRDE_SYNTAX;
        break;
      case '\'':
        if (!dq)
          sq ^= 1;
        break;
      case '"':
        if (!sq)
          dq ^= 1;
        break;
      case '(':
        if (np) {
          np++;
          break;
        }
        // fallthrough
      case ')':
        if (np) {
          np--;
          break;
        }
        // fallthrough
      case '\n':
      case '|':
      case '&':
      case ';':
      case '<':
      case '>':
      case '{':
      case '}':
        if (!(sq | dq | np))
          return WRDE_BADCHAR;
        break;
      case '$':
        if (sq)
          break;
        if (s[i + 1] == '(' && s[i + 2] == '(') {
          i += 2;
          np += 2;
          break;
        } else if (s[i + 1] != '(')
          break;
        // fallthrough
      case '`':
        if (sq)
          break;
        return WRDE_CMDSUB;
      }
    }
  }

  size_t wc = 0;
  char **wv = nullptr;

  if (flags & WRDE_APPEND) {
    wc = we->we_wordc;
    wv = we->we_wordv;
  }

  size_t i = wc;
  if (flags & WRDE_DOOFFS) {
    if (we->we_offs > SIZE_MAX / sizeof(void *) / 4)
      goto nospace;
    i += we->we_offs;
  } else {
    we->we_offs = 0;
  }

  // Create a pipe and fork /bin/sh to do the expansion.
  int p[2];
  if (pipe(p) < 0)
    goto nospace;

  // Set close-on-exec on the read end.
  fcntl(p[0], F_SETFD, FD_CLOEXEC);
  fcntl(p[1], F_SETFD, FD_CLOEXEC);

  {
    const char *redir = (flags & WRDE_SHOWERR) ? "" : "2>/dev/null";
    pid_t pid = fork();
    if (pid < 0) {
      close(p[0]);
      close(p[1]);
      goto nospace;
    }
    if (pid == 0) {
      // Child: redirect stdout to pipe write end.
      if (p[1] != STDOUT_FILENO) {
        dup2(p[1], STDOUT_FILENO);
        close(p[1]);
      } else {
        fcntl(STDOUT_FILENO, F_SETFD, 0);
      }
      close(p[0]);
      execl("/bin/sh", "sh", "-c",
            "eval \"printf %s\\\\\\\\0 x $1 $2\"", "sh", s, redir,
            static_cast<char *>(nullptr));
      _exit(1);
    }
    close(p[1]);

    // Read the first word (should be "x" sentinel).
    char *sentinel = read_word(p[0]);
    if (!sentinel) {
      close(p[0]);
      reap(pid);
      return WRDE_SYNTAX;
    }
    free(sentinel);

    size_t l = wv ? i + 1 : 0;
    char *w;
    int err = 0;

    while ((w = read_word(p[0])) != nullptr) {
      if (i + 1 >= l) {
        l += l / 2 + 10;
        char **tmp = static_cast<char **>(realloc(wv, l * sizeof(char *)));
        if (!tmp) {
          free(w);
          err = WRDE_NOSPACE;
          break;
        }
        wv = tmp;
      }
      wv[i++] = w;
      wv[i] = nullptr;
    }

    close(p[0]);
    reap(pid);

    if (!wv)
      wv = static_cast<char **>(calloc(i + 1, sizeof(*wv)));

    we->we_wordv = wv;
    we->we_wordc = i;

    if (flags & WRDE_DOOFFS) {
      if (wv) {
        for (size_t j = we->we_offs; j > 0; --j)
          we->we_wordv[j - 1] = nullptr;
      }
      we->we_wordc -= we->we_offs;
    }
    return err;
  }

nospace:
  if (!(flags & WRDE_APPEND)) {
    we->we_wordc = 0;
    we->we_wordv = nullptr;
  }
  return WRDE_NOSPACE;
}

} // namespace

LLVM_LIBC_FUNCTION(int, wordexp,
                   (const char *__restrict words,
                    wordexp_t *__restrict pwordexp, int flags)) {
  return do_wordexp(words, pwordexp, flags);
}

LLVM_LIBC_FUNCTION(void, wordfree, (wordexp_t * pwordexp)) {
  if (!pwordexp->we_wordv)
    return;
  for (size_t i = 0; i < pwordexp->we_wordc; ++i)
    free(pwordexp->we_wordv[pwordexp->we_offs + i]);
  free(pwordexp->we_wordv);
  pwordexp->we_wordv = nullptr;
  pwordexp->we_wordc = 0;
}

} // namespace LIBC_NAMESPACE_DECL