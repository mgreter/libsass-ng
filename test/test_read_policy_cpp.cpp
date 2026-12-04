#include "test.hpp"
#include <sass.h>
#include "compiler.hpp"
#include <stdexcept>
#include <cstdlib>
#include <new>

#if defined(TEST_POLICY_WRAP)
static bool observe_temporary = false;
static bool observed_acquire = false;
static int fail_limit = 0;
extern "C" SassVfsStatus ADDCALL __real_sass_vfs_set_byte_limit(SassVfs*, size_t);
extern "C" SassVfsStatus ADDCALL __real_sass_vfs_set_file_limit(SassVfs*, size_t);
extern "C" SassVfsStatus ADDCALL __real_sass_vfs_acquire(SassVfs*, const char*, SassVfsView**);
extern "C" SassVfsStatus ADDCALL __wrap_sass_vfs_set_byte_limit(SassVfs* vfs, size_t limit)
{
  if (observe_temporary && fail_limit == 1) return SASS_VFS_OUT_OF_MEMORY;
  return __real_sass_vfs_set_byte_limit(vfs, limit);
}
extern "C" SassVfsStatus ADDCALL __wrap_sass_vfs_set_file_limit(SassVfs* vfs, size_t limit)
{
  if (observe_temporary && fail_limit == 2) return SASS_VFS_OUT_OF_MEMORY;
  return __real_sass_vfs_set_file_limit(vfs, limit);
}
extern "C" SassVfsStatus ADDCALL __wrap_sass_vfs_acquire(SassVfs* vfs, const char* path, SassVfsView** view)
{
  if (observe_temporary) {
    observed_acquire = true;
    assert(sass_vfs_get_byte_limit(vfs) == 0);
    assert(sass_vfs_get_file_limit(vfs) == 0);
  }
  return __real_sass_vfs_acquire(vfs, path, view);
}
#endif

#if defined(TEST_POLICY_STATIC_RUNTIME)
static bool fail_next_new = false;
void* operator new(std::size_t n)
{
  if (fail_next_new) { fail_next_new = false; throw std::bad_alloc(); }
  void* p = std::malloc(n ? n : 1);
  if (!p) throw std::bad_alloc();
  return p;
}
void operator delete(void* p) noexcept { std::free(p); }
void* operator new[](std::size_t n) { return ::operator new(n); }
void operator delete[](void* p) noexcept { ::operator delete(p); }
#if __cplusplus >= 201402L
void operator delete(void* p, std::size_t) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::size_t) noexcept { ::operator delete(p); }
#endif
#endif

static SassVfsStatus ADDCALL throwing_loader(void*, SassVfsBuffer*)
{
  throw std::runtime_error("loader failure");
}

static SassVfsStatus ADDCALL small_loader(void*, SassVfsContent* content)
{
  content->bytes = "xx";
  content->length = 2;
  content->ownership = SASS_VFS_BUFFER_BORROWED;
  return SASS_VFS_OK;
}

static void attached_limits_remain_effective()
{
  SassVfs* vfs = sass_vfs_create();
  SassCompiler* compiler = sass_make_compiler();
  assert(vfs && compiler);
  assert(sass_vfs_set_byte_limit(vfs, 1) == SASS_VFS_OK);
  assert(sass_vfs_register_content_loader(vfs, "/virtual/large", NULL, small_loader) == SASS_VFS_OK);
  assert(sass_vfs_file_copy(vfs, "/virtual/exact", "x", 1, NULL, NULL) == SASS_VFS_OK);
  assert(sass_compiler_set_vfs(compiler, vfs) == SASS_VFS_OK);
  SassVfsBuffer output = { NULL, 0, NULL, NULL };
  assert(sass_compiler_read_file(compiler, "/virtual/exact", &output) == SASS_VFS_OK);
  assert(output.bytes && output.length == 1 && output.bytes[0] == 'x');
  sass_free_memory(output.bytes);
  assert(sass_compiler_read_file(compiler, "/virtual/large", &output) == SASS_VFS_LIMIT);
  assert(!output.bytes && output.length == 0 && sass_vfs_get_byte_limit(vfs) == 1);
  sass_delete_compiler(compiler);
  sass_vfs_delete(vfs);

  vfs = sass_vfs_create();
  compiler = sass_make_compiler();
  assert(vfs && compiler && sass_vfs_set_file_limit(vfs, 1) == SASS_VFS_OK);
  assert(sass_vfs_file_copy(vfs, "/virtual/first", "x", 1, NULL, NULL) == SASS_VFS_OK);
  assert(sass_vfs_register_content_loader(vfs, "/virtual/second", NULL, small_loader) == SASS_VFS_OK);
  assert(sass_compiler_set_vfs(compiler, vfs) == SASS_VFS_OK);
  assert(sass_compiler_read_file(compiler, "/virtual/first", &output) == SASS_VFS_OK);
  sass_free_memory(output.bytes);
  assert(sass_compiler_read_file(compiler, "/virtual/second", &output) == SASS_VFS_LIMIT);
  assert(!output.bytes && output.length == 0 && sass_vfs_get_file_limit(vfs) == 1);
  sass_delete_compiler(compiler);
  sass_vfs_delete(vfs);
}

#if defined(TEST_POLICY_WRAP)
static void unrestricted_temporary_limits()
{
  SassVfs* defaults = sass_vfs_create();
  assert(defaults);
  assert(sass_vfs_get_byte_limit(defaults) == 64u * 1024u * 1024u);
  assert(sass_vfs_get_file_limit(defaults) == 1024);
  sass_vfs_delete(defaults);
  SassCompiler* compiler = sass_make_compiler();
  assert(compiler);
  SassVfsBuffer output = { NULL, 0, NULL, NULL };
  observe_temporary = true;
  observed_acquire = false;
  assert(sass_compiler_read_file(compiler, __FILE__, &output) == SASS_VFS_OK);
  observe_temporary = false;
  assert(observed_acquire && output.bytes && output.length);
  sass_free_memory(output.bytes);
  sass_delete_compiler(compiler);

  for (int failure = 1; failure <= 2; ++failure) {
    compiler = sass_make_compiler();
    assert(compiler);
    output.bytes = reinterpret_cast<char*>(1);
    output.length = 99;
    observed_acquire = false;
    fail_limit = failure;
    observe_temporary = true;
    assert(sass_compiler_read_file(compiler, __FILE__, &output) == SASS_VFS_OUT_OF_MEMORY);
    observe_temporary = false;
    fail_limit = 0;
    assert(!observed_acquire && !output.bytes && output.length == 0);
    sass_delete_compiler(compiler);
  }
}
#endif

static void loader_failure_does_not_fall_back()
{
  SassVfs* vfs = sass_vfs_create();
  SassCompiler* compiler = sass_make_compiler();
  assert(vfs && compiler);
  assert(sass_vfs_set_disk_fallback(vfs, true) == SASS_VFS_OK);
  assert(sass_vfs_register(vfs, "/virtual/error", NULL, throwing_loader) == SASS_VFS_OK);
  assert(sass_compiler_set_vfs(compiler, vfs) == SASS_VFS_OK);
  assert(sass_compiler_set_read_policy(compiler, SASS_READ_VIRTUAL_ONLY) == SASS_VFS_OK);
  SassVfsBuffer output = { NULL, 0, NULL, NULL };
  assert(sass_compiler_read_file(compiler, "/virtual/error", &output) == SASS_VFS_INTERNAL_ERROR);
  assert(!output.bytes && output.length == 0);
  sass_delete_compiler(compiler);
  sass_vfs_delete(vfs);
}

static void failed_parse_freezes_configuration()
{
  SassCompiler* compiler = sass_make_compiler();
  assert(compiler);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_parse(compiler);
  assert(sass_compiler_get_status(compiler) != 0);
  assert(sass_compiler_set_read_policy(compiler, SASS_READ_VIRTUAL_ONLY) == SASS_VFS_INVALID_ARGUMENT);
  sass_delete_compiler(compiler);
}

static void plugin_discovery_is_blocked()
{
  SassCompiler* compiler = sass_make_compiler();
  assert(compiler && sass_compiler_set_read_policy(compiler, SASS_READ_VIRTUAL_ONLY) == SASS_VFS_OK);
  bool denied = false;
  try { Sass::Compiler::unwrap(compiler).loadPlugins("plugin-path"); }
  catch (const std::runtime_error&) { denied = true; }
  assert(denied);
  sass_delete_compiler(compiler);

  compiler = sass_make_compiler();
  assert(compiler && sass_compiler_set_no_filesystem(compiler) == SASS_VFS_OK);
  denied = false;
  try { Sass::Compiler::unwrap(compiler).loadPlugins("plugin-path"); }
  catch (const std::runtime_error&) { denied = true; }
  assert(denied);
  sass_delete_compiler(compiler);

  compiler = sass_make_compiler();
  assert(compiler);
  Sass::Compiler::unwrap(compiler).loadPlugins("nonexistent-plugin-path");
  assert(sass_compiler_set_read_policy(compiler, SASS_READ_VIRTUAL_ONLY) == SASS_VFS_INVALID_ARGUMENT);
  sass_delete_compiler(compiler);
}

#if defined(TEST_POLICY_STATIC_RUNTIME)
static void failed_install_denies_future_reads()
{
  SassCompiler* compiler = sass_make_compiler();
  assert(compiler);
  fail_next_new = true;
  assert(sass_compiler_set_read_policy(compiler, SASS_READ_VIRTUAL_ONLY) == SASS_VFS_OUT_OF_MEMORY);
  fail_next_new = false;
  SassVfsBuffer output = { NULL, 0, NULL, NULL };
  assert(sass_compiler_read_file(compiler, "any", &output) == SASS_VFS_DENIED);
  assert(!output.bytes);
  assert(!sass_compiler_find_file("any", compiler));
  assert(sass_compiler_set_vfs(compiler, NULL) == SASS_VFS_INVALID_ARGUMENT);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_parse(compiler);
  assert(sass_compiler_get_status(compiler) != 0);
  sass_delete_compiler(compiler);

  compiler = sass_make_compiler();
  assert(compiler);
  fail_next_new = true;
  assert(sass_compiler_set_no_filesystem(compiler) == SASS_VFS_OUT_OF_MEMORY);
  fail_next_new = false;
  assert(sass_compiler_read_file(compiler, "any", &output) == SASS_VFS_DENIED);
  sass_compiler_write_output(compiler);
  assert(sass_compiler_get_status(compiler) != 0);
  sass_delete_compiler(compiler);
}
#endif

int main()
{
  TEST_BEGIN();
  TEST_RUN(attached_limits_remain_effective());
#if defined(TEST_POLICY_WRAP)
  TEST_RUN(unrestricted_temporary_limits());
#endif
  TEST_RUN(loader_failure_does_not_fall_back());
  TEST_RUN(failed_parse_freezes_configuration());
  TEST_RUN(plugin_discovery_is_blocked());
#if defined(TEST_POLICY_STATIC_RUNTIME)
  TEST_RUN(failed_install_denies_future_reads());
#endif
  return TEST_END();
}
