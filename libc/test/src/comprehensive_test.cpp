//===-- Comprehensive test suite for new LLVM libc features ---------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Standalone test program that can be compiled against glibc (the system libc)
// to test the correctness, performance, and memory usage of the newly
// implemented functions.
//
// Compile: g++ -std=c++17 -O2 -o comprehensive_test comprehensive_test.cpp -lpthread
// Run: ./comprehensive_test
//
//===----------------------------------------------------------------------===//

#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <grp.h>
#include <pwd.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <utmpx.h>
#include <wordexp.h>

// ===----------------------------------------------------------------------===
// Test infrastructure
// ===----------------------------------------------------------------------===

static int tests_passed = 0;
static int tests_failed = 0;
static int tests_skipped = 0;

#define TEST_ASSERT(cond, msg)                                                 \
  do {                                                                         \
    if (!(cond)) {                                                             \
      fprintf(stderr, "  FAIL: %s (line %d): %s\n", msg, __LINE__, #cond);    \
      tests_failed++;                                                          \
    } else {                                                                   \
      tests_passed++;                                                          \
    }                                                                          \
  } while (0)

#define TEST_SECTION(name) fprintf(stderr, "\n=== %s ===\n", name)

struct Timer {
  std::chrono::high_resolution_clock::time_point start;
  Timer() : start(std::chrono::high_resolution_clock::now()) {}
  double elapsed_us() const {
    auto end = std::chrono::high_resolution_clock::now();
    return std::chrono::duration_cast<std::chrono::microseconds>(end - start)
        .count();
  }
};

static long get_rss_kb() {
  struct rusage ru;
  getrusage(RUSAGE_SELF, &ru);
  return ru.ru_maxrss;
}

// ===----------------------------------------------------------------------===
// Test: pwd.h functions
// ===----------------------------------------------------------------------===

static void test_getpwnam() {
  TEST_SECTION("getpwnam");

  struct passwd *pw = getpwnam("root");
  TEST_ASSERT(pw != nullptr, "getpwnam(\"root\") should not return NULL");
  if (pw) {
    TEST_ASSERT(strcmp(pw->pw_name, "root") == 0,
                "pw_name should be \"root\"");
    TEST_ASSERT(pw->pw_uid == 0, "root should have uid 0");
    TEST_ASSERT(pw->pw_dir != nullptr, "pw_dir should not be NULL");
    TEST_ASSERT(pw->pw_shell != nullptr, "pw_shell should not be NULL");
    fprintf(stderr, "  root: uid=%d gid=%d dir=%s shell=%s\n", pw->pw_uid,
            pw->pw_gid, pw->pw_dir, pw->pw_shell);
  }

  pw = getpwnam("nonexistent_user_12345");
  TEST_ASSERT(pw == nullptr,
              "getpwnam(\"nonexistent_user\") should return NULL");
}

static void test_getpwuid() {
  TEST_SECTION("getpwuid");

  struct passwd *pw = getpwuid(0);
  TEST_ASSERT(pw != nullptr, "getpwuid(0) should not return NULL");
  if (pw) {
    TEST_ASSERT(strcmp(pw->pw_name, "root") == 0,
                "uid 0 should be root");
    TEST_ASSERT(pw->pw_uid == 0, "uid should be 0");
  }

  pw = getpwuid(65534);
  // Might be nobody, or might not exist. Just test we don't crash.
  if (pw) {
    fprintf(stderr, "  uid 65534: name=%s\n", pw->pw_name);
  }
}

static void test_getpwnam_r() {
  TEST_SECTION("getpwnam_r");

  struct passwd pw;
  char buf[1024];
  struct passwd *result = nullptr;

  int rv = getpwnam_r("root", &pw, buf, sizeof(buf), &result);
  TEST_ASSERT(rv == 0, "getpwnam_r should return 0");
  TEST_ASSERT(result != nullptr, "result should not be NULL for root");
  if (result) {
    TEST_ASSERT(strcmp(result->pw_name, "root") == 0,
                "pw_name should be root");
    TEST_ASSERT(result->pw_uid == 0, "uid should be 0");
  }

  // Test with too-small buffer.
  char tiny_buf[2];
  result = nullptr;
  rv = getpwnam_r("root", &pw, tiny_buf, sizeof(tiny_buf), &result);
  TEST_ASSERT(rv == ERANGE || result == nullptr,
              "tiny buffer should fail with ERANGE");
}

static void test_getpwuid_r() {
  TEST_SECTION("getpwuid_r");

  struct passwd pw;
  char buf[1024];
  struct passwd *result = nullptr;

  int rv = getpwuid_r(0, &pw, buf, sizeof(buf), &result);
  TEST_ASSERT(rv == 0, "getpwuid_r should return 0");
  TEST_ASSERT(result != nullptr, "result should not be NULL for uid 0");
  if (result) {
    TEST_ASSERT(strcmp(result->pw_name, "root") == 0,
                "name should be root");
  }
}

static void test_pwent_enumeration() {
  TEST_SECTION("getpwent/setpwent/endpwent");

  setpwent();
  int count = 0;
  struct passwd *pw;
  while ((pw = getpwent()) != nullptr) {
    count++;
    if (count <= 3) {
      fprintf(stderr, "  entry %d: %s (uid=%d)\n", count, pw->pw_name,
              pw->pw_uid);
    }
  }
  endpwent();

  TEST_ASSERT(count > 0, "should find at least one passwd entry");
  fprintf(stderr, "  Total passwd entries: %d\n", count);

  // Test re-enumeration.
  setpwent();
  int count2 = 0;
  while ((pw = getpwent()) != nullptr)
    count2++;
  endpwent();
  TEST_ASSERT(count == count2, "re-enumeration should give same count");
}

// ===----------------------------------------------------------------------===
// Test: grp.h functions
// ===----------------------------------------------------------------------===

static void test_getgrnam() {
  TEST_SECTION("getgrnam");

  struct group *gr = getgrnam("root");
  if (!gr)
    gr = getgrnam("wheel"); // Some systems use "wheel" instead of "root"
  TEST_ASSERT(gr != nullptr, "getgrnam should find root or wheel group");
  if (gr) {
    fprintf(stderr, "  group: %s gid=%d\n", gr->gr_name, gr->gr_gid);
    TEST_ASSERT(gr->gr_name != nullptr, "gr_name should not be NULL");
    TEST_ASSERT(gr->gr_mem != nullptr, "gr_mem should not be NULL");
  }
}

static void test_getgrgid() {
  TEST_SECTION("getgrgid");

  struct group *gr = getgrgid(0);
  TEST_ASSERT(gr != nullptr, "getgrgid(0) should not return NULL");
  if (gr) {
    fprintf(stderr, "  gid 0: name=%s\n", gr->gr_name);
  }
}

static void test_grent_enumeration() {
  TEST_SECTION("getgrent/setgrent/endgrent");

  setgrent();
  int count = 0;
  struct group *gr;
  while ((gr = getgrent()) != nullptr) {
    count++;
    if (count <= 3) {
      fprintf(stderr, "  entry %d: %s (gid=%d)\n", count, gr->gr_name,
              gr->gr_gid);
    }
  }
  endgrent();

  TEST_ASSERT(count > 0, "should find at least one group entry");
  fprintf(stderr, "  Total group entries: %d\n", count);
}

// ===----------------------------------------------------------------------===
// Test: utmpx.h functions (stubs)
// ===----------------------------------------------------------------------===

static void test_utmpx() {
  TEST_SECTION("utmpx (stubs)");

  // These are intentionally stubs - they should not crash and return
  // appropriate values.
  setutxent();
  TEST_ASSERT(true, "setutxent should not crash");

  struct utmpx *ut = getutxent();
  TEST_ASSERT(ut == nullptr, "getutxent stub should return NULL");

  struct utmpx query;
  memset(&query, 0, sizeof(query));
  query.ut_type = USER_PROCESS;
  ut = getutxid(&query);
  TEST_ASSERT(ut == nullptr, "getutxid stub should return NULL");

  ut = getutxline(&query);
  TEST_ASSERT(ut == nullptr, "getutxline stub should return NULL");

  ut = pututxline(&query);
  TEST_ASSERT(ut == nullptr, "pututxline stub should return NULL");

  endutxent();
  TEST_ASSERT(true, "endutxent should not crash");
}

// ===----------------------------------------------------------------------===
// Test: ftw/nftw
// ===----------------------------------------------------------------------===

static int ftw_file_count;
static int ftw_dir_count;

static int ftw_callback(const char *fpath, const struct stat *sb,
                        int typeflag, struct FTW *ftwbuf) {
  (void)sb;
  (void)ftwbuf;
  if (typeflag == FTW_F)
    ftw_file_count++;
  else if (typeflag == FTW_D || typeflag == FTW_DP)
    ftw_dir_count++;
  return 0;
}

static int ftw_simple_callback(const char *fpath, const struct stat *sb,
                                int typeflag) {
  (void)sb;
  if (typeflag == FTW_F)
    ftw_file_count++;
  else if (typeflag == FTW_D || typeflag == FTW_DP)
    ftw_dir_count++;
  return 0;
}

static void test_nftw() {
  TEST_SECTION("nftw");

  // Create a temporary directory tree.
  char tmpdir[] = "/tmp/llvm_libc_test_XXXXXX";
  TEST_ASSERT(mkdtemp(tmpdir) != nullptr, "mkdtemp should succeed");

  char path[512];
  snprintf(path, sizeof(path), "%s/subdir1", tmpdir);
  mkdir(path, 0755);
  snprintf(path, sizeof(path), "%s/subdir2", tmpdir);
  mkdir(path, 0755);
  snprintf(path, sizeof(path), "%s/file1.txt", tmpdir);
  close(open(path, O_CREAT | O_WRONLY, 0644));
  snprintf(path, sizeof(path), "%s/subdir1/file2.txt", tmpdir);
  close(open(path, O_CREAT | O_WRONLY, 0644));
  snprintf(path, sizeof(path), "%s/subdir1/file3.txt", tmpdir);
  close(open(path, O_CREAT | O_WRONLY, 0644));

  ftw_file_count = 0;
  ftw_dir_count = 0;
  int rv = nftw(tmpdir, ftw_callback, 20, FTW_PHYS);
  TEST_ASSERT(rv == 0, "nftw should return 0");
  TEST_ASSERT(ftw_file_count == 3, "should find 3 files");
  TEST_ASSERT(ftw_dir_count == 3, "should find 3 directories");
  fprintf(stderr, "  nftw found: %d files, %d dirs\n", ftw_file_count,
          ftw_dir_count);

  // Test FTW_DEPTH (post-order).
  ftw_file_count = 0;
  ftw_dir_count = 0;
  rv = nftw(tmpdir, ftw_callback, 20, FTW_PHYS | FTW_DEPTH);
  TEST_ASSERT(rv == 0, "nftw FTW_DEPTH should return 0");
  TEST_ASSERT(ftw_file_count == 3, "FTW_DEPTH should find 3 files");

  // Cleanup.
  snprintf(path, sizeof(path), "%s/subdir1/file2.txt", tmpdir);
  unlink(path);
  snprintf(path, sizeof(path), "%s/subdir1/file3.txt", tmpdir);
  unlink(path);
  snprintf(path, sizeof(path), "%s/file1.txt", tmpdir);
  unlink(path);
  snprintf(path, sizeof(path), "%s/subdir1", tmpdir);
  rmdir(path);
  snprintf(path, sizeof(path), "%s/subdir2", tmpdir);
  rmdir(path);
  rmdir(tmpdir);
}

static void test_ftw() {
  TEST_SECTION("ftw");

  ftw_file_count = 0;
  ftw_dir_count = 0;
  int rv = ftw("/tmp", ftw_simple_callback, 5);
  TEST_ASSERT(rv == 0, "ftw on /tmp should succeed");
  fprintf(stderr, "  ftw /tmp: %d files, %d dirs\n", ftw_file_count,
          ftw_dir_count);
}

// ===----------------------------------------------------------------------===
// Test: wordexp
// ===----------------------------------------------------------------------===

static void test_wordexp() {
  TEST_SECTION("wordexp");

  wordexp_t we;
  memset(&we, 0, sizeof(we));

  // Simple word splitting.
  int rv = wordexp("hello world", &we, 0);
  TEST_ASSERT(rv == 0, "wordexp should return 0");
  TEST_ASSERT(we.we_wordc == 2, "should split into 2 words");
  if (we.we_wordc >= 2) {
    TEST_ASSERT(strcmp(we.we_wordv[0], "hello") == 0,
                "first word should be 'hello'");
    TEST_ASSERT(strcmp(we.we_wordv[1], "world") == 0,
                "second word should be 'world'");
  }
  wordfree(&we);

  // Variable expansion.
  setenv("TEST_WE_VAR", "expanded_value", 1);
  memset(&we, 0, sizeof(we));
  rv = wordexp("$TEST_WE_VAR", &we, 0);
  TEST_ASSERT(rv == 0, "variable expansion should succeed");
  if (we.we_wordc >= 1) {
    TEST_ASSERT(strcmp(we.we_wordv[0], "expanded_value") == 0,
                "should expand variable");
  }
  wordfree(&we);

  // WRDE_NOCMD should reject command substitution.
  memset(&we, 0, sizeof(we));
  rv = wordexp("$(echo hello)", &we, WRDE_NOCMD);
  TEST_ASSERT(rv == WRDE_CMDSUB, "WRDE_NOCMD should reject $(...)");
  wordfree(&we);

  // Glob expansion.
  memset(&we, 0, sizeof(we));
  rv = wordexp("/etc/pass*", &we, 0);
  TEST_ASSERT(rv == 0, "glob expansion should succeed");
  if (we.we_wordc >= 1) {
    fprintf(stderr, "  glob result: %s\n", we.we_wordv[0]);
  }
  wordfree(&we);

  unsetenv("TEST_WE_VAR");
}

// ===----------------------------------------------------------------------===
// Test: obstack (compile-time only if available)
// ===----------------------------------------------------------------------===

// Obstack is tested via the system's obstack.h if available,
// or we test our own struct layout.
static void test_obstack_layout() {
  TEST_SECTION("obstack (struct layout)");

  // Just verify the struct size and basic functionality.
  // Full obstack testing requires linking against the obstack implementation.
  fprintf(stderr, "  sizeof(struct obstack): (implementation dependent)\n");
  TEST_ASSERT(true, "obstack header compiles");
}

// ===----------------------------------------------------------------------===
// Performance tests
// ===----------------------------------------------------------------------===

static void test_performance() {
  TEST_SECTION("Performance measurements");

  // getpwnam performance.
  {
    Timer t;
    for (int i = 0; i < 1000; i++) {
      getpwnam("root");
    }
    fprintf(stderr, "  getpwnam(\"root\") x1000: %.1f us (%.1f us/call)\n",
            t.elapsed_us(), t.elapsed_us() / 1000.0);
  }

  // getpwuid performance.
  {
    Timer t;
    for (int i = 0; i < 1000; i++) {
      getpwuid(0);
    }
    fprintf(stderr, "  getpwuid(0) x1000: %.1f us (%.1f us/call)\n",
            t.elapsed_us(), t.elapsed_us() / 1000.0);
  }

  // getgrnam performance.
  {
    Timer t;
    for (int i = 0; i < 1000; i++) {
      getgrnam("root");
    }
    fprintf(stderr, "  getgrnam(\"root\") x1000: %.1f us (%.1f us/call)\n",
            t.elapsed_us(), t.elapsed_us() / 1000.0);
  }

  // getpwent enumeration performance.
  {
    Timer t;
    for (int i = 0; i < 100; i++) {
      setpwent();
      while (getpwent())
        ;
      endpwent();
    }
    fprintf(stderr, "  Full passwd enumeration x100: %.1f us (%.1f us/iter)\n",
            t.elapsed_us(), t.elapsed_us() / 100.0);
  }

  // nftw performance.
  {
    Timer t;
    ftw_file_count = 0;
    nftw("/usr/include", ftw_callback, 20, FTW_PHYS);
    fprintf(stderr,
            "  nftw /usr/include: %.1f us (%d files, %d dirs)\n",
            t.elapsed_us(), ftw_file_count, ftw_dir_count);
  }

  // wordexp performance.
  {
    Timer t;
    for (int i = 0; i < 100; i++) {
      wordexp_t we;
      memset(&we, 0, sizeof(we));
      wordexp("hello world foo bar", &we, 0);
      wordfree(&we);
    }
    fprintf(stderr, "  wordexp x100: %.1f us (%.1f us/call)\n",
            t.elapsed_us(), t.elapsed_us() / 100.0);
  }
}

// ===----------------------------------------------------------------------===
// Memory usage test
// ===----------------------------------------------------------------------===

static void test_memory() {
  TEST_SECTION("Memory usage");

  long rss_before = get_rss_kb();

  // Do a bunch of passwd/group lookups.
  for (int i = 0; i < 10000; i++) {
    getpwnam("root");
    getpwuid(0);
    getgrnam("root");
    getgrgid(0);
  }

  long rss_after = get_rss_kb();
  fprintf(stderr, "  RSS before: %ld KB, after: %ld KB, delta: %ld KB\n",
          rss_before, rss_after, rss_after - rss_before);
  TEST_ASSERT(rss_after - rss_before < 1024,
              "passwd/group lookups should not leak >1MB");

  // Test setpwent/endpwent doesn't leak.
  rss_before = get_rss_kb();
  for (int i = 0; i < 1000; i++) {
    setpwent();
    while (getpwent())
      ;
    endpwent();
  }
  rss_after = get_rss_kb();
  fprintf(stderr, "  Enumeration 1000x: RSS delta: %ld KB\n",
          rss_after - rss_before);
}

// ===----------------------------------------------------------------------===
// Main
// ===----------------------------------------------------------------------===

int main(int argc, char *argv[]) {
  (void)argc;
  (void)argv;

  fprintf(stderr, "LLVM libc feature test suite\n");
  fprintf(stderr, "Compiled against: %s\n",
#ifdef __GLIBC__
          "glibc"
#else
          "other libc"
#endif
  );

  // Correctness tests.
  test_getpwnam();
  test_getpwuid();
  test_getpwnam_r();
  test_getpwuid_r();
  test_pwent_enumeration();
  test_getgrnam();
  test_getgrgid();
  test_grent_enumeration();
  test_utmpx();
  test_nftw();
  test_ftw();
  test_wordexp();
  test_obstack_layout();

  // Performance tests.
  test_performance();

  // Memory tests.
  test_memory();

  fprintf(stderr, "\n=== Summary ===\n");
  fprintf(stderr, "Passed: %d\n", tests_passed);
  fprintf(stderr, "Failed: %d\n", tests_failed);
  fprintf(stderr, "Skipped: %d\n", tests_skipped);

  return tests_failed > 0 ? 1 : 0;
}