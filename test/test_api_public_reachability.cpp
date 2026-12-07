#include "content_helpers.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <cstdlib>
#include <new>
#include <sass.h>

#ifdef TEST_API_WRAP_REALLOC
extern "C" void* __real_realloc(void*, size_t);
static bool fail_realloc = false;
static size_t failed_reallocs = 0;
extern "C" void* __wrap_realloc(void* ptr, size_t size)
{
  if (fail_realloc) {
    fail_realloc = false;
    ++failed_reallocs;
    return NULL;
  }
  return __real_realloc(ptr, size);
}
#endif

static long allocation_countdown = -1;
static size_t allocation_count = 0;
static size_t injected_failures = 0;
static void* watched_allocation = NULL;
static size_t watched_deletions = 0;

void* operator new(std::size_t size)
{
  if (allocation_countdown >= 0) {
    ++allocation_count;
    if (allocation_countdown-- == 0) {
      allocation_countdown = -1;
      ++injected_failures;
      throw std::bad_alloc();
    }
  }
  if (void* memory = std::malloc(size ? size : 1)) return memory;
  throw std::bad_alloc();
}

void operator delete(void* memory) noexcept
{
  if (memory && memory == watched_allocation) ++watched_deletions;
  std::free(memory);
}
void* operator new[](std::size_t size) { return ::operator new(size); }
void operator delete[](void* memory) noexcept { ::operator delete(memory); }
#if __cplusplus >= 201402L
void operator delete(void* memory, std::size_t) noexcept { ::operator delete(memory); }
void operator delete[](void* memory, std::size_t) noexcept { ::operator delete(memory); }
#endif

static const char* import_path;
static int import_calls;

static struct SassImportList* import_file(const char* url,
  struct SassImporter* importer, struct SassCompiler* compiler)
{
  struct SassImportList* list = sass_make_import_list();
  struct SassImport* item;
  (void)importer;
  (void)compiler;
  assert(strcmp(url, "virtual") == 0);
  assert(list != NULL);
  item = test_owned_import(url, import_path, NULL, NULL, SASS_IMPORT_SCSS);
  assert(item != NULL);
  sass_import_list_push(list, item);
  ++import_calls;
  return list;
}

static void check_import(const char* path, int expected_success)
{
  struct SassCompiler* compiler = sass_make_compiler();
  struct SassImport* input = test_content_import("@import 'virtual';", "entry.scss");
  struct SassImporter* importer = sass_make_importer(import_file, 0, NULL);
  const char* text;
  assert(compiler != NULL && input != NULL && importer != NULL);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_logger_colors(compiler, false);
  sass_compiler_set_logger_unicode(compiler, false);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_add_custom_importer(compiler, importer);
  import_path = path;
  import_calls = 0;
  sass_compiler_parse(compiler);
  if (!sass_compiler_get_status(compiler)) sass_compiler_compile(compiler);
  if (!sass_compiler_get_status(compiler)) sass_compiler_render(compiler);
  assert(import_calls == 1);
  if (expected_success) {
    assert(sass_compiler_get_status(compiler) == 0);
    text = sass_compiler_get_output_string(compiler);
    assert(text != NULL && strstr(text, "b: c;") != NULL);
  } else {
    assert(sass_compiler_get_status(compiler) != 0);
    text = sass_error_get_string(sass_compiler_get_error(compiler));
    assert(text != NULL && strstr(text, "Can't find stylesheet") != NULL);
  }
  sass_delete_compiler(compiler);
}

static void ignore_option(struct SassGetOpt* parser, union SassOptionValue value)
{
  (void)parser;
  (void)value;
}

static void check_option_assignment(void)
{
  struct SassCompiler* compiler = sass_make_compiler();
  struct SassGetOpt* parser;
  const char* text;
  assert(compiler != NULL);
  sass_compiler_set_suppress_stderr(compiler, true);
  parser = sass_make_getopt(compiler);
  assert(parser != NULL);
  sass_getopt_register_option(parser, 'x', "example", "", true, NULL, false,
    NULL, NULL, ignore_option);
  sass_getopt_parse(parser, "--example=value");
  sass_delete_getopt(parser);
  assert(sass_compiler_get_status(compiler) != 0);
  text = sass_error_get_string(sass_compiler_get_error(compiler));
  assert(text != NULL && strstr(text, "option '--example' doesn't allow an argument") != NULL);
  sass_delete_compiler(compiler);
}

static SassCompiler* make_sweep_compiler(void)
{
  SassCompiler* compiler = sass_make_compiler();
  SassImport* input = test_content_import("a { value: 42; }", "entry.scss");
  assert(compiler && input);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  return compiler;
}

typedef void (*CompilerPhase)(SassCompiler*);

static SassCompiler* prepare_sweep_compiler(int phase)
{
  SassCompiler* compiler = make_sweep_compiler();
  if (phase > 0) sass_compiler_parse(compiler);
  if (phase > 1) sass_compiler_compile(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  return compiler;
}

static void check_phase_allocation_failures(int phase, CompilerPhase run)
{
  SassCompiler* compiler = prepare_sweep_compiler(phase);
  allocation_count = 0;
  allocation_countdown = 1000000;
  run(compiler);
  allocation_countdown = -1;
  size_t total = allocation_count;
  assert(total < 1000000);
  if (total == 0) fputs("SKIP: phase sweep found no intercepted allocations on this runtime\n", stderr);
  assert(sass_compiler_get_status(compiler) == 0);
  sass_delete_compiler(compiler);

  for (size_t i = 0; i < total; ++i) {
    compiler = prepare_sweep_compiler(phase);
    size_t before = injected_failures;
    allocation_countdown = static_cast<long>(i);
    run(compiler);
    allocation_countdown = -1;
    assert(injected_failures == before + 1);
    assert(sass_compiler_get_status(compiler) == 2);
    assert(sass_error_get_status(sass_compiler_get_error(compiler)) == 2);
    sass_delete_compiler(compiler);
  }
  compiler = make_sweep_compiler();
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(strstr(sass_compiler_get_output_string(compiler), "value: 42;") != NULL);
  sass_delete_compiler(compiler);
}

static void check_importer_registration_failure(bool header)
{
  SassCompiler* compiler = make_sweep_compiler();
  SassImporter* importer = sass_make_importer(import_file, 0, NULL);
  assert(importer != NULL);
  size_t before = injected_failures;
  watched_allocation = importer;
  watched_deletions = 0;
  allocation_countdown = 0;
  if (header) sass_compiler_add_custom_header(compiler, importer);
  else sass_compiler_add_custom_importer(compiler, importer);
  allocation_countdown = -1;
  if (injected_failures == before) {
    // Without any intercepted allocation the registration simply succeeds and
    // the compiler takes ownership; the failure path cannot be exercised.
    fputs("SKIP: importer registration performed no intercepted allocations on this runtime\n", stderr);
    assert(watched_deletions == 0);
    watched_allocation = NULL;
    sass_delete_compiler(compiler);
    return;
  }
  assert(injected_failures == before + 1);
  assert(watched_deletions == 1);
  watched_allocation = NULL;
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(strstr(sass_compiler_get_output_string(compiler), "value: 42;") != NULL);
  sass_delete_compiler(compiler);
}

#ifdef TEST_API_WRAP_REALLOC
static void check_error_json_realloc_failure(void)
{
  SassCompiler* compiler = sass_make_compiler();
  SassImport* input = test_content_import("a { x: $undefined; }", "entry.scss");
  assert(compiler && input);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  assert(sass_compiler_get_status(compiler) != 0);
  const SassError* error = sass_compiler_get_error(compiler);
  size_t before = failed_reallocs;
  fail_realloc = true;
  char* json = sass_error_get_json(error);
  fail_realloc = false;
  assert(failed_reallocs == before + 1);
  assert(json && strcmp(json, "{\"status\":9999}") == 0);
  sass_free_c_string(json);
  json = sass_error_get_json(error);
  assert(json && strstr(json, "Undefined variable") != NULL);
  sass_free_c_string(json);
  sass_delete_compiler(compiler);
}
#endif

int main(void)
{
  TEST_BEGIN();
  TEST_RUN(check_option_assignment());
  TEST_RUN(check_import("module-comment-fixtures/_upstream.scss", 1));
  TEST_RUN(check_import("module-comment-fixtures/__missing_api_reachability_991d.scss", 0));
  TEST_RUN(check_phase_allocation_failures(0, sass_compiler_parse));
  TEST_RUN(check_phase_allocation_failures(1, sass_compiler_compile));
  TEST_RUN(check_importer_registration_failure(false));
  TEST_RUN(check_importer_registration_failure(true));
#ifdef TEST_API_WRAP_REALLOC
  TEST_RUN(check_error_json_realloc_failure());
#else
  TEST_CASE_SKIP("error JSON realloc failure requires linker wrapping", [&] {
    fprintf(stderr, "SKIP: error JSON realloc failure requires linker wrapping\n");
  });
#endif
  sass_print_stdout("api stdout sentinel\n");
  return TEST_END();
}
