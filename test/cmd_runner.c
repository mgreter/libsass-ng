/* SPDX-License-Identifier: MIT
 * Windows cmd.exe native-test process and harness driver; see ../LICENSE.
 */
#include <errno.h>
#include <fcntl.h>
#include <io.h>
#include <direct.h>
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <windows.h>

static void die(const char *what)
{
  fprintf(stderr, "native test runner: %s: %s\n", what, strerror(errno));
  exit(1);
}

static void runtime_path(const char *compiler, const char *directory)
{
  char executable[32768], path[32768];
  const char *old = getenv("PATH");
  if (!*directory) {
    DWORD n = SearchPathA(NULL, compiler, ".exe", sizeof(executable), executable, NULL);
    char *slash;
    if (!n || n >= sizeof(executable)) {
      fprintf(stderr, "native test runner: cannot locate compiler '%s' on PATH\n", compiler);
      exit(1);
    }
    slash = strrchr(executable, '\\');
    if (!slash) { fprintf(stderr, "native test runner: invalid compiler path\n"); exit(1); }
    *slash = '\0';
    directory = executable;
  }
  if (snprintf(path, sizeof(path), "%s;%s", directory, old ? old : "") >= (int)sizeof(path)) {
    fprintf(stderr, "native test runner: PATH too long\n"); exit(1);
  }
  if (_putenv_s("PATH", path)) die("setting PATH");
}

static int execute(const char *exe, const char *arg1, const char *arg2, const char *log, int append)
{
  int fd, out, err, status;
  const char *args[4] = { exe, arg1, arg2, NULL };
  fflush(stdout); fflush(stderr);
  fd = _open(log, _O_WRONLY | _O_CREAT | (append ? _O_APPEND : _O_TRUNC) | _O_BINARY, _S_IREAD | _S_IWRITE);
  if (fd < 0) die(log);
  out = _dup(1); err = _dup(2);
  if (out < 0 || err < 0 || _dup2(fd, 1) || _dup2(fd, 2)) die("redirecting output");
  _close(fd);
  status = (int)_spawnv(_P_WAIT, exe, args);
  if (_dup2(out, 1) || _dup2(err, 2)) die("restoring output");
  _close(out); _close(err);
  if (status == -1) die(exe);
  return status;
}

static char *read_log(const char *path)
{
  FILE *f = fopen(path, "rb");
  long size;
  char *data;
  if (!f || fseek(f, 0, SEEK_END) || (size = ftell(f)) < 0 || fseek(f, 0, SEEK_SET)) die(path);
  data = (char *)malloc((size_t)size + 1);
  if (!data || fread(data, 1, (size_t)size, f) != (size_t)size || fclose(f)) die(path);
  data[size] = '\0';
  return data;
}

static void contains(const char *log, const char *text)
{
  char *data = read_log(log);
  if (!strstr(data, text)) {
    fprintf(stderr, "native test runner: %s missing '%s'\n%s\n", log, text, data);
    free(data); exit(1);
  }
  free(data);
}

static void show(const char *log)
{
  char *data = read_log(log);
  fputs(data, stdout);
  free(data);
}

static void harness(const char *build, const char *c, const char *cpp)
{
  char log[32768];
  const char *modes[] = {"fail", "empty", "no-assertions"};
  size_t i;
  int status;
  printf("[SUITE RUN] test_harness\n");
  snprintf(log, sizeof(log), "%s/harness-pass.log", build);
  status = execute(c, NULL, NULL, log, 0); show(log); if (status) exit(1);
  snprintf(log, sizeof(log), "%s/harness-cpp-pass.log", build);
  status = execute(cpp, NULL, NULL, log, 0); show(log); if (status) exit(1);
  contains(log, "3 cases, 5 assertions");
  snprintf(log, sizeof(log), "%s/harness-cpp-fail.log", build);
  status = execute(cpp, "fail", NULL, log, 0);
  if (!status || status == 77) { fprintf(stderr, "C++ harness accepted failure\n"); exit(1); }
  contains(log, "assertion failed:"); contains(log, ":: failure diagnostics name their case");
  for (i = 0; i < sizeof(modes)/sizeof(modes[0]); ++i) {
    snprintf(log, sizeof(log), "%s/harness-%s.log", build, modes[i]);
    status = execute(c, modes[i], NULL, log, 0);
    if (!status || status == 77) { fprintf(stderr, "C harness accepted %s\n", modes[i]); exit(1); }
    contains(log, "assertion failed:"); contains(log, "[FAIL]");
  }
  snprintf(log, sizeof(log), "%s/harness-fail.log", build);
  contains(log, "intentional failure"); contains(log, "harness failure control"); contains(log, "harness_selftest.c:");
  puts("[PASS] harness rejects failing named cases and empty execution under NDEBUG");
  puts("[SUITE PASS] test_harness");
}

int main(int argc, char **argv)
{
  int status;
  if (argc < 7) { fprintf(stderr, "native test runner: invalid arguments\n"); return 1; }
  runtime_path(argv[2], argv[3]);
  if (!strcmp(argv[1], "harness") && argc == 7) {
    harness(argv[4], argv[5], argv[6]); return 0;
  }
  if (strcmp(argv[1], "run") || argc < 7 || argc > 9) {
    fprintf(stderr, "native test runner: invalid mode\n"); return 1;
  }
  printf("[SUITE RUN] %s\n", argv[4]);
  if (_chdir(argv[5])) die(argv[5]);
  status = execute(argv[6], argc > 7 ? argv[7] : NULL, argc > 8 ? argv[8] : NULL, "output.log", 0);
  if (!status && !strcmp(argv[4], "test_api_995"))
    status = execute(argv[6], "--pwd-only", NULL, "output.log", 1);
  show("output.log");
  if (status == 77) printf("[SUITE SKIP] %s\n", argv[4]);
  else if (status) { printf("[SUITE FAIL] %s (%d)\n", argv[4], status); return 1; }
  else printf("[SUITE PASS] %s\n", argv[4]);
  return 0;
}
