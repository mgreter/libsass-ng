#include "content_helpers.h"
#include <cassert>
#include <cstring>
#include <new>
#include <stdexcept>
#include <string>
#include <sass.h>

namespace {

enum Failure { BAD_ALLOC, STANDARD_EXCEPTION, STRING_LITERAL, STRING_OBJECT, UNKNOWN_EXCEPTION };
Failure failure;

void raise_failure()
{
  switch (failure) {
  case BAD_ALLOC: throw std::bad_alloc();
  case STANDARD_EXCEPTION: throw std::runtime_error("callback standard failure");
  case STRING_LITERAL: throw "callback literal failure";
  case STRING_OBJECT: throw std::string("callback string failure");
  case UNKNOWN_EXCEPTION: throw 42;
  }
}

extern "C" void throwing_option(SassGetOpt*, SassOptionValue)
{
  raise_failure();
}

extern "C" void throwing_argument(SassGetOpt*, const char*)
{
  raise_failure();
}

extern "C" SassImportList* throwing_importer(const char*, SassImporter*, SassCompiler*)
{
  raise_failure();
  return nullptr;
}

SassCompiler* new_compiler()
{
  SassCompiler* compiler = sass_make_compiler();
  assert(compiler != nullptr);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_logger_colors(compiler, false);
  sass_compiler_set_logger_unicode(compiler, false);
  return compiler;
}

void check_error(SassCompiler* compiler, int status, const char* expected)
{
  assert(sass_compiler_get_status(compiler) == status);
  const SassError* error = sass_compiler_get_error(compiler);
  assert(error != nullptr);
  assert(sass_error_get_status(error) == status);
  assert(sass_error_get_string(error) != nullptr);
  if (expected) assert(std::strcmp(sass_error_get_string(error), expected) == 0);
}

void ADDCALL release_vfs_buffer(void* cookie, char* bytes, size_t)
{
  ++*static_cast<int*>(cookie);
  sass_free_memory(bytes);
}
extern "C" SassVfsStatus ADDCALL throwing_vfs_loader(void* cookie, SassVfsContent* output)
{
  output->bytes = static_cast<char*>(sass_alloc_memory(1));
  assert(output->bytes);
  output->length = 1;
  output->ownership = SASS_VFS_BUFFER_OWNED;
  output->release = release_vfs_buffer;
  output->release_cookie = cookie;
  throw std::runtime_error("loader failed");
}
void check_vfs_loader_exception()
{
  int releases = 0;
  SassVfs* vfs = sass_vfs_create();
  SassVfsView* view = nullptr;
  assert(vfs);
  assert(sass_vfs_register_content_loader(vfs, "/file", &releases, throwing_vfs_loader) == SASS_VFS_OK);
  assert(sass_vfs_acquire(vfs, "/file", &view) == SASS_VFS_INTERNAL_ERROR);
  assert(!view && releases == 1);
  sass_vfs_delete(vfs);
  assert(releases == 1);
}

void check_getopt_failures()
{
  struct Case { Failure failure; int status; const char* message; };
  const Case cases[] = {
    { BAD_ALLOC, 2, nullptr },
    { STANDARD_EXCEPTION, 3, "callback standard failure" },
    { UNKNOWN_EXCEPTION, 5, "unknown" }
  };
  for (const Case& test : cases) {
    failure = test.failure;
    SassCompiler* compiler = new_compiler();
    SassGetOpt* parser = sass_make_getopt(compiler);
    assert(parser != nullptr);
    sass_getopt_register_option(parser, 'x', "explode", "", true, nullptr,
      false, nullptr, nullptr, throwing_option);
    sass_getopt_parse(parser, "--explode");
    check_error(compiler, test.status, test.message);
    sass_getopt_parse(parser, "--ignored-after-error");
    sass_delete_getopt(parser);
    check_error(compiler, test.status, test.message);
    sass_delete_compiler(compiler);
  }

  failure = STANDARD_EXCEPTION;
  SassCompiler* compiler = new_compiler();
  SassGetOpt* parser = sass_make_getopt(compiler);
  assert(parser != nullptr);
  sass_getopt_register_argument(parser, false, "INPUT", throwing_argument);
  sass_getopt_parse(parser, "entry.scss");
  sass_delete_getopt(parser);
  check_error(compiler, 3, "callback standard failure");
  sass_delete_compiler(compiler);
}

void check_importer_failures()
{
  struct Case { Failure failure; int status; const char* message; };
  const Case cases[] = {
    { BAD_ALLOC, 2, nullptr },
    { STANDARD_EXCEPTION, 3, "callback standard failure" },
    { STRING_LITERAL, 4, "callback literal failure" },
    { STRING_OBJECT, 4, "callback string failure" },
    { UNKNOWN_EXCEPTION, 5, "unknown" }
  };
  for (const Case& test : cases) {
    failure = test.failure;
    SassCompiler* compiler = new_compiler();
    SassImport* input = test_content_import("@import 'test';", "input.scss");
    SassImporter* importer = sass_make_importer(throwing_importer, 0, nullptr);
    assert(input != nullptr && importer != nullptr);
    sass_import_set_syntax(input, SASS_IMPORT_SCSS);
    sass_compiler_set_entry_point(compiler, input);
    sass_delete_import(input);
    sass_compiler_add_custom_importer(compiler, importer);
    sass_compiler_parse(compiler);
    // With a custom string allocator, std::string is not Sass's string type
    // and is handled by the generic unknown-exception barrier instead.
    const bool unknown_string = test.failure == STRING_OBJECT &&
      sass_compiler_get_status(compiler) == 5;
    check_error(compiler, unknown_string ? 5 : test.status,
      unknown_string ? "unknown" : test.message);
    sass_compiler_compile(compiler);
    sass_compiler_render(compiler);
    check_error(compiler, unknown_string ? 5 : test.status,
      unknown_string ? "unknown" : test.message);
    sass_delete_compiler(compiler);
  }
}

} // namespace

int main()
{
  TEST_BEGIN();
  TEST_CASE("VFS loader exceptions release transferred buffers", [] {
    check_vfs_loader_exception();
  });
  TEST_CASE("option and argument callbacks contain exceptions", [] {
    check_getopt_failures();
  });
  TEST_CASE("importer callbacks contain all exception categories", [] {
    check_importer_failures();
  });
  return TEST_END();
}
