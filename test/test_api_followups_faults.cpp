#include "content_helpers.h"
#include <sass.h>
#include <cassert>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <new>

#if defined(TEST_FOLLOWUP_GNU_WRAP) && defined(_WIN32) && defined(__GNUC__)
static long fail_after = -1;
static long live_allocations = 0;
static size_t failures = 0;
static void* watched_source = NULL;
static void* watched_map = NULL;
static int source_frees = 0;
static int map_frees = 0;
static int fail_write_after = -1;

void* operator new(std::size_t size)
{
  if (fail_after >= 0 && fail_after-- == 0) {
    ++failures;
    throw std::bad_alloc();
  }
  void* ptr = std::malloc(size ? size : 1);
  if (!ptr) throw std::bad_alloc();
  ++live_allocations;
  return ptr;
}
void operator delete(void* ptr) noexcept
{
  if (ptr) --live_allocations;
  std::free(ptr);
}
void* operator new[](std::size_t size) { return ::operator new(size); }
void operator delete[](void* ptr) noexcept { ::operator delete(ptr); }
#if __cplusplus >= 201402L
void operator delete(void* ptr, std::size_t) noexcept { ::operator delete(ptr); }
void operator delete[](void* ptr, std::size_t) noexcept { ::operator delete(ptr); }
#endif
extern "C" void __real_sass_free_memory(void*);
extern "C" void __wrap_sass_free_memory(void* ptr)
{
  if (ptr && ptr == watched_source) ++source_frees;
  if (ptr && ptr == watched_map) ++map_frees;
  __real_sass_free_memory(ptr);
}
extern "C" int __real_write(int, const void*, unsigned int);
extern "C" int __wrap_write(int fd, const void* data, unsigned int size)
{
  if (fail_write_after >= 0 && fail_write_after-- == 0) {
    errno = ENOSPC;
    return -1;
  }
  return __real_write(fd, data, size);
}

static bool import_attempt(long index)
{
  const long before = live_allocations;
  watched_source = sass_copy_c_string(".x { color: red; }");
  watched_map = sass_copy_c_string("{\"version\":3}");
  assert(watched_source && watched_map);
  source_frees = map_frees = 0;
  size_t prior_failures = failures;
  fail_after = index;
  SassBuffer source = { static_cast<char*>(watched_source), strlen(static_cast<char*>(watched_source)), NULL, NULL };
  SassBuffer map = { static_cast<char*>(watched_map), strlen(static_cast<char*>(watched_map)), NULL, NULL };
  SassImport* input = NULL;
  SassContentStatus status = sass_make_import_take("a-long-virtual-import-path-for-allocation.scss",
    "an-even-longer-absolute-import-path-for-allocation.scss", source, map, SASS_IMPORT_SCSS, &input);
  fail_after = -1;
  if (input) {
    assert(status == SASS_CONTENT_OK && failures == prior_failures);
    assert(source_frees == 1 && map_frees == 1);
    sass_delete_import(input);
  } else {
    assert(status != SASS_CONTENT_OK && failures == prior_failures + 1);
    assert(source_frees == 0 && map_frees == 0);
    sass_free_memory(watched_source);
    sass_free_memory(watched_map);
  }
  assert(source_frees == 1 && map_frees == 1);
  watched_source = watched_map = NULL;
  assert(live_allocations == before);
  return input != NULL;
}

static SassCompiler* compiler()
{
  SassCompiler* c = sass_make_compiler();
  SassImport* input = test_content_import(".x { color: red; }", "input.scss");
  assert(c && input);
  sass_compiler_set_logger_colors(c, false);
  sass_compiler_set_logger_unicode(c, false);
  sass_compiler_set_entry_point(c, input);
  sass_delete_import(input);
  return c;
}

static void test_write_failures()
{
  SassCompiler* c = compiler();
  sass_compiler_set_output_path(c, "NUL");
  fail_write_after = 0;
  assert(sass_compiler_execute(c) == 1);
  assert(fail_write_after == -1 && sass_compiler_get_status(c) == 1);
  assert(std::strstr(sass_error_get_string(sass_compiler_get_error(c)), "Error writing output file") != NULL);
  sass_delete_compiler(c);

  c = compiler();
  sass_compiler_parse(c);
  sass_compiler_compile(c);
  sass_compiler_set_srcmap_mode(c, SASS_SRCMAP_CREATE);
  sass_compiler_set_srcmap_path(c, "NUL");
  sass_compiler_render(c);
  assert(sass_compiler_get_status(c) == 0);
  fail_write_after = 0;
  sass_compiler_write_srcmap(c);
  assert(fail_write_after == -1 && sass_compiler_get_status(c) == 3);
  assert(std::strcmp(sass_error_get_string(sass_compiler_get_error(c)), "Error writing srcmap file") == 0);
  sass_delete_compiler(c);

  c = compiler();
  sass_compiler_set_output_path(c, "NUL");
  sass_compiler_set_srcmap_mode(c, SASS_SRCMAP_CREATE);
  sass_compiler_set_srcmap_path(c, "NUL");
  fail_write_after = 1;
  assert(sass_compiler_execute(c) == 3);
  assert(fail_write_after == -1 && sass_compiler_get_status(c) == 3);
  assert(std::strcmp(sass_error_get_string(sass_compiler_get_error(c)), "Error writing srcmap file") == 0);
  sass_delete_compiler(c);
}

int main()
{
  TEST_BEGIN();
  TEST_CASE("import allocation failures retain caller ownership until cleanup", [&] {
    /* Warm up diagnostic and deferred-destruction state before leak comparisons. */
    SassImport* warm = test_owned_import("warm.scss", "warm.scss",
      sass_copy_c_string("a {}"), NULL, SASS_IMPORT_SCSS);
    assert(warm);
    sass_delete_import(warm);
    import_attempt(0);
    size_t prior_failures = failures;
    bool success = false;
    for (long i = 0; i != 64 && !success; ++i) success = import_attempt(i);
    assert(success && failures - prior_failures >= 5);
    assert(import_attempt(-1));
  });
  TEST_RUN(test_write_failures());
  return TEST_END();
}
#else
#include <cstdio>
int main()
{
  std::fputs("SKIP: requires GNU Windows --wrap and static runtime\n", stderr);
  return 77;
}
#endif
