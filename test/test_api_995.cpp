#include "content_helpers.h"
#include "string_utils.hpp"
#include "file.hpp"
#include <sass.h>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <stdexcept>
#include <cerrno>

#if defined(TEST_API_995_WRAP_WRITE) && defined(_WIN32) && defined(__GNUC__)
extern "C" int __real_write(int, const void*, unsigned int);
static bool fail_write = false;
static size_t write_failures = 0;
extern "C" int __wrap_write(int fd, const void* data, unsigned int size)
{
  if (fail_write) {
    fail_write = false;
    ++write_failures;
    errno = ENOSPC;
    return -1;
  }
  return __real_write(fd, data, size);
}
#endif

static long fail_after = -1;
static size_t allocation_count = 0;
static size_t failures = 0;
static void* watched = NULL;
static size_t deletions = 0;
static long live_allocations = 0;

void* operator new(std::size_t size)
{
  if (fail_after >= 0) {
    ++allocation_count;
    if (fail_after-- == 0) {
      ++failures;
      throw std::bad_alloc();
    }
  }
  if (void* p = std::malloc(size ? size : 1)) {
    ++live_allocations;
    return p;
  }
  throw std::bad_alloc();
}
void operator delete(void* p) noexcept
{
  if (p && p == watched) ++deletions;
  if (p) --live_allocations;
  std::free(p);
}
void* operator new[](std::size_t size) { return ::operator new(size); }
void operator delete[](void* p) noexcept { ::operator delete(p); }
#if __cplusplus >= 201402L
void operator delete(void* p, std::size_t) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::size_t) noexcept { ::operator delete(p); }
#endif

static SassCompiler* compiler_for(const char* source)
{
  SassCompiler* c = sass_make_compiler();
  SassImport* input = test_content_import(source, "api-995.scss");
  assert(c && input);
  sass_compiler_set_suppress_stderr(c, true);
  sass_compiler_set_logger_colors(c, false);
  sass_compiler_set_logger_unicode(c, false);
  sass_compiler_set_output_style(c, SASS_STYLE_EXPANDED);
  sass_compiler_set_entry_point(c, input);
  sass_delete_import(input);
  sass_compiler_parse(c);
  assert(sass_compiler_get_status(c) == 0);
  return c;
}

static void check_recovery()
{
  SassCompiler* c = compiler_for("a { value: 42; }");
  sass_compiler_compile(c);
  sass_compiler_render(c);
  assert(sass_compiler_get_status(c) == 0);
  assert(std::strcmp(sass_compiler_get_output_string(c), "a {\n  value: 42;\n}\n") == 0);
  sass_delete_compiler(c);
}

static void check_diagnostic_allocation_failures(const char* source, bool error)
{
  SassCompiler* c = compiler_for(source);
  allocation_count = 0;
  fail_after = 1000000;
  sass_compiler_compile(c);
  fail_after = -1;
  const size_t count = allocation_count;
  assert(count < 1000000);
  if (count == 0) std::fputs("SKIP: compile diagnostics sweep found no intercepted allocations on this runtime\n", stderr);
  assert(sass_compiler_get_status(c) == (error ? 1 : 0));
  if (error) assert(std::strcmp(sass_error_get_string(sass_compiler_get_error(c)),
    "\"API failure with enough text to require diagnostic string allocation\"") == 0);
  else assert(sass_compiler_get_warn_string(c) != NULL);
  sass_delete_compiler(c);
  for (size_t i = 0; i < count; ++i) {
    c = compiler_for(source);
    const size_t before = failures;
    fail_after = static_cast<long>(i);
    sass_compiler_compile(c);
    fail_after = -1;
    assert(failures == before + 1);
    const int status = sass_compiler_get_status(c);
    // Stream insertion may absorb bad_alloc and retain a successful compile.
    assert(status == 2 || status == (error ? 1 : 0));
    assert(sass_error_get_status(sass_compiler_get_error(c)) == status);
    if (status == 0) {
      sass_compiler_render(c);
      assert(sass_compiler_get_status(c) == 0);
      assert(std::strcmp(sass_compiler_get_output_string(c), "a {\n  value: 42;\n}\n") == 0);
    }
    sass_delete_compiler(c);
  }
  check_recovery();
}

static void check_import_list_allocation_failure()
{
  SassImportList* list = sass_make_import_list();
  assert(list);
  bool failed = false;
  for (size_t i = 0; i < 4096 && !failed; ++i) {
    SassImport* item = test_content_import("a {}", "list.scss");
    assert(item);
    watched = item;
    deletions = 0;
    const size_t before = failures;
    const size_t size = sass_import_list_size(list);
    fail_after = 0;
    sass_import_list_push(list, item);
    fail_after = -1;
    failed = failures != before;
    assert(sass_import_list_size(list) == size + (failed ? 0 : 1));
#ifndef SASS_CUSTOM_ALLOCATOR
    // With the custom allocator, class-level pool delete bypasses
    // the global delete watch, so the deletion cannot be observed.
    assert(deletions == (failed ? 1u : 0u));
#endif
    watched = NULL;
  }
  assert(failed);
  const size_t size = sass_import_list_size(list);
  SassImport* recovery = test_content_import("b {}", "recovery.scss");
  assert(recovery);
  sass_import_list_push(list, recovery);
  assert(sass_import_list_size(list) == size + 1);
  sass_delete_import_list(list);
}

#ifdef TEST_API_995_STATIC_RUNTIME
static int option_calls = 0;
static bool throw_option = false;
static const std::runtime_error option_error(
  "Option callback failed with a diagnostic long enough to allocate a stream buffer");
static void option_callback(SassGetOpt*, SassOptionValue value)
{
  ++option_calls;
  assert(value.boolean);
  if (throw_option) {
    fail_after = 1;
    throw option_error;
  }
}

static void check_getopt_secondary_allocation_failure()
{
  SassCompiler* c = sass_make_compiler();
  assert(c);
  sass_compiler_set_suppress_stderr(c, true);
  SassGetOpt* parser = sass_make_getopt(c);
  assert(parser);
  sass_getopt_register_option(parser, 'x', "example", "", true, NULL,
    false, NULL, NULL, option_callback);
  const size_t before = failures;
  throw_option = true;
  sass_getopt_parse(parser, "--example");
  fail_after = -1;
  throw_option = false;
  assert(failures == before + 1);
  assert(option_calls == 1);
  // Formatting failed before the compiler error was set; the parser is reusable.
  assert(sass_compiler_get_status(c) == 0);
  sass_getopt_parse(parser, "--example");
  assert(option_calls == 2);
  assert(sass_compiler_get_status(c) == 0);
  sass_delete_getopt(parser);
  sass_delete_compiler(c);
}
#else
static void check_getopt_secondary_allocation_failure()
{
  std::fputs("SKIP: secondary getopt allocation failure requires TEST_API_995_STATIC_RUNTIME and a static C++ runtime\n", stderr);
}
#endif

static void check_output_write_failure()
{
#if defined(TEST_API_995_WRAP_WRITE) && defined(_WIN32) && defined(__GNUC__)
  for (int error = 0; error != 2; ++error) {
    SassCompiler* c = compiler_for(error ? "@error 'original error';" : "a { value: 42; }");
    sass_compiler_compile(c);
    if (!error) sass_compiler_render(c);
    assert(sass_compiler_get_status(c) == error);
    sass_compiler_set_output_path(c, "NUL");
    const size_t before = write_failures;
    fail_write = true;
    sass_compiler_write_output(c);
    fail_write = false;
    assert(write_failures == before + 1);
    assert(sass_compiler_get_status(c) == 1);
    assert(std::strcmp(sass_error_get_string(sass_compiler_get_error(c)),
      "Error writing output file <NUL> (No space left on device)") == 0);
    sass_delete_compiler(c);
  }
  SassCompiler* c = compiler_for("a { value: 42; }");
  sass_compiler_compile(c);
  sass_compiler_render(c);
  sass_compiler_set_output_path(c, "NUL");
  sass_compiler_write_output(c);
  assert(sass_compiler_get_status(c) == 0);
  assert(std::strcmp(sass_compiler_get_output_string(c), "a {\n  value: 42;\n}\n") == 0);
  sass_delete_compiler(c);
#else
  std::fputs("SKIP: output write failure requires GNU Windows linker --wrap=write and TEST_API_995_WRAP_WRITE\n", stderr);
#endif
}

static void check_unwritable_error_stylesheet()
{
  SassCompiler* c = compiler_for("@error 'original error';");
  sass_compiler_compile(c);
  assert(sass_compiler_get_status(c) == 1);
  assert(std::strcmp(sass_error_get_string(sass_compiler_get_error(c)), "\"original error\"") == 0);
  // An existing directory cannot be opened as an output file on supported hosts.
  sass_compiler_set_output_path(c, ".");
  sass_compiler_write_output(c);
  assert(sass_compiler_get_status(c) == 1);
  assert(std::strcmp(sass_error_get_string(sass_compiler_get_error(c)), "\"original error\"") == 0);
  sass_delete_compiler(c);
}

static void check_color_result(const char* source, const char* expected, bool error = false)
{
  SassCompiler* c = compiler_for(source);
  sass_compiler_set_precision(c, 5);
  sass_compiler_compile(c);
  if (!error) sass_compiler_render(c);
  assert(sass_compiler_get_status(c) == (error ? 1 : 0));
  const char* result = error ? sass_error_get_string(sass_compiler_get_error(c))
    : sass_compiler_get_output_string(c);
  assert(result && std::strcmp(result, expected) == 0);
  sass_delete_compiler(c);
}

static void check_color_helpers()
{
  check_color_result(
    "@use 'sass:color'; $mapped: color.to-gamut(lch(50% 140 90deg), "
    "$space: rgb, $method: local-minde); .gamut { mapped: $mapped; "
    "valid: color.is-in-gamut($mapped, rgb); }",
    ".gamut {\n  mapped: lch(50.13134% 55.00643 92.15731deg);\n  valid: true;\n}\n");
  check_color_result("a { numeric: saturate(0.5); special: saturate(var(--amount)); }",
    "a {\n  numeric: saturate(0.5);\n  special: saturate(var(--amount));\n}\n");
  check_color_result("a { value: saturate(red); }", "$amount: red is not a number.", true);
  check_color_result("@use 'sass:color'; a { value: color.to-gamut(red, $space: 3, $method: clip); }",
    "$space: 3 is not a string.", true);
  check_color_result("@use 'sass:color'; a { default: color.to-gamut(red, $method: clip); "
    "named: color.to-gamut(red, $space: rgb, $method: clip); }",
    "a {\n  default: red;\n  named: red;\n}\n");
  check_color_result("@use 'sass:color'; a { "
    "negative-lch: color.change(lch(50% 20 30deg), $chroma: -10, $space: lch); "
    "negative-oklch: color.change(oklch(0.5 0.2 30deg), $chroma: -0.1, $space: oklch); "
    "lightness: color.change(lch(50% 20 30deg), $lightness: 120%, $space: lch); "
    "lightness-oklch: color.change(oklch(0.5 0.2 30deg), $lightness: 2, $space: oklch); "
    "missing: color.change(lch(none 20 30deg), $chroma: -10, $space: lch); "
    "missing-oklch: color.change(oklch(none 0.2 30deg), $chroma: -0.1, $space: oklch); }",
    "a {\n  negative-lch: lch(50% 10 210deg);\n"
    "  negative-oklch: oklch(50% 0.1 210deg);\n"
    "  lightness: color-mix(in lch, color(xyz 1.65694 1.60409 1.54) 100%, black);\n"
    "  lightness-oklch: color-mix(in oklch, color(xyz 8.70201 7.74452 6.1891) 100%, black);\n"
    "  missing: lch(none 10 210deg);\n"
    "  missing-oklch: oklch(none 0.1 210deg);\n}\n");
}

static void check_split_allocation_failures()
{
#ifndef SASS_CUSTOM_ALLOCATOR
  const sass::string word(96, 'x');
  sass::string input;
  for (int i = 0; i < 64; ++i) {
    if (i) input += ',';
    input += "  " + word + "  ";
  }
  allocation_count = 0;
  fail_after = 1000000;
  auto parts = Sass::StringUtils::split(input, ',');
  fail_after = -1;
  const size_t count = allocation_count;
  assert(count < 1000000);
  if (count == 0) std::fputs("SKIP: split sweep found no intercepted allocations on this runtime\n", stderr);
  assert(parts.size() == 64);
  for (const auto& part : parts) assert(part == word);
  for (size_t i = 0; i < count; ++i) {
    const long live_before = live_allocations;
    const size_t failed_before = failures;
    bool caught = false;
    fail_after = static_cast<long>(i);
    try {
      auto failed = Sass::StringUtils::split(input, ',');
      fail_after = -1;
    }
    catch (const std::bad_alloc&) {
      fail_after = -1;
      caught = true;
    }
    assert(caught && failures == failed_before + 1);
    assert(live_allocations == live_before);
  }
  auto recovered = Sass::StringUtils::split(input, ',');
  assert(recovered == parts);
#else
  std::fputs("SKIP: split new-failure sweep requires the standard allocator\n", stderr);
#endif
}

static void unused_option(SassGetOpt*, SassOptionValue) { assert(false); }

static SassGetOpt* ambiguous_parser(SassCompiler* c, bool short_option)
{
  SassGetOpt* parser = sass_make_getopt(c);
  assert(parser);
  if (short_option) {
    sass_getopt_register_option(parser, 'x', "first", "", true, NULL, false, NULL, NULL, unused_option);
    sass_getopt_register_option(parser, 'x', "second", "", true, NULL, false, NULL, NULL, unused_option);
    sass_getopt_register_option(parser, 'x', "third", "", true, NULL, false, NULL, NULL, unused_option);
  }
  else {
    sass_getopt_populate_options(parser);
    sass_getopt_parse(parser, "--style");
  }
  return parser;
}

static void check_ambiguous_option_allocation_failures(bool short_option)
{
  const char* argument = short_option ? "-x" : "c";
  size_t count = 0;
  for (size_t attempt = 0; attempt <= count; ++attempt) {
    SassCompiler* c = sass_make_compiler();
    assert(c);
    sass_compiler_set_suppress_stderr(c, true);
    sass_compiler_set_logger_colors(c, false);
    SassGetOpt* parser = ambiguous_parser(c, short_option);
    const size_t before = failures;
    allocation_count = 0;
    fail_after = attempt == 0 ? 1000000 : static_cast<long>(attempt - 1);
    sass_getopt_parse(parser, argument);
    fail_after = -1;
    if (attempt == 0) {
      count = allocation_count;
      assert(count < 1000000);
      if (count == 0) std::fputs("SKIP: ambiguous option sweep found no intercepted allocations on this runtime\n", stderr);
      assert(sass_compiler_get_status(c) == 9);
      const char* expected = short_option
        ? "option '-x' is ambiguous1 (internal error)'--first' '--second' '--third'"
        : "enum 'c' for option '--style' is ambiguous (possibilities are 'compact' or 'compressed')";
      const char* actual = sass_error_get_string(sass_compiler_get_error(c));
      assert(std::strcmp(actual, expected) == 0);
    }
    else {
      assert(failures == before + 1);
      const int status = sass_compiler_get_status(c);
      assert(status == 2 || status == 9);
      assert(sass_error_get_status(sass_compiler_get_error(c)) == status);
    }
    sass_delete_getopt(parser);
    sass_delete_compiler(c);
  }
  check_recovery();
}

static SassCompiler* lookup_compiler()
{
  SassCompiler* c = sass_make_compiler();
  assert(c);
  const sass::string path(96, 'x');
  sass_compiler_add_include_paths(c, path.c_str());
  sass_compiler_add_include_paths(c, (path + "-second").c_str());
  sass_compiler_add_include_paths(c, ".");
  return c;
}

static void check_lookup_allocation_failures()
{
  SassCompiler* c = lookup_compiler();
  allocation_count = 0;
  fail_after = 1000000;
  char* result = sass_compiler_find_file(__FILE__, c);
  fail_after = -1;
  const size_t count = allocation_count;
  assert(result && count < 1000000);
  if (count == 0) std::fputs("SKIP: find-file sweep found no intercepted allocations on this runtime\n", stderr);
  const sass::string expected(result);
  sass_free_c_string(result);
  sass_delete_compiler(c);
  for (size_t i = 0; i < count; ++i) {
    c = lookup_compiler();
    const size_t before = failures;
    fail_after = static_cast<long>(i);
    result = sass_compiler_find_file(__FILE__, c);
    fail_after = -1;
    assert(failures == before + 1);
    if (result) assert(expected == result);
    sass_free_c_string(result);
    result = sass_compiler_find_file(__FILE__, c);
    assert(result && expected == result);
    sass_free_c_string(result);
    assert(sass_compiler_get_status(c) == 0);
    sass_delete_compiler(c);
  }
}

static void check_pwd_allocation_failures()
{
#if defined(TEST_API_995_STATIC_RUNTIME) && !defined(SASS_CUSTOM_ALLOCATOR)
  const sass::string expected = Sass::get_pwd();
  assert(!expected.empty() && expected.back() == '/');
  allocation_count = 0;
  fail_after = 1000000;
  {
    const sass::string result = Sass::get_pwd();
    fail_after = -1;
    assert(result == expected);
  }
  const size_t count = allocation_count;
  if (count == 0) {
    std::fputs("SKIP: current-directory path uses no intercepted allocations on this runtime\n", stderr);
    return;
  }
  assert(count < 1000000);
  for (size_t i = 0; i < count; ++i) {
    const long live_before = live_allocations;
    const size_t failed_before = failures;
    bool caught = false;
    fail_after = static_cast<long>(i);
    try {
      const sass::string result = Sass::get_pwd();
      fail_after = -1;
    }
    catch (const std::bad_alloc&) {
      fail_after = -1;
      caught = true;
    }
    assert(caught && failures == failed_before + 1);
    assert(live_allocations == live_before);
    {
      const sass::string recovered = Sass::get_pwd();
      assert(recovered == expected);
    }
    assert(live_allocations == live_before);
  }
#else
  std::fputs("SKIP: current-directory allocation sweep requires TEST_API_995_STATIC_RUNTIME and the standard allocator\n", stderr);
#endif
}

static void check_unit_warning_allocation_failures()
{
  const char* source = "@use 'sass:color'; a { value: color.adjust(red, $alpha: -0.5averylongunknownunitname); }";
  const char* css = "a {\n  value: rgba(255, 0, 0, 0.5);\n}\n";
  const char* warning =
    "DEPRECATION WARNING [function-units] on line 1, column 31 of api-995.scss:\n"
    "$alpha: Passing a number with unit averylongunknownunitname is deprecated.\n\n"
    "To preserve current behavior: calc($alpha / 1averylongunknownunitname)\n\n"
    "More info: https://sass-lang.com/d/function-units\n\n"
    "  ,\n"
    "1 | @use 'sass:color'; a { value: color.adjust(red, $alpha: -0.5averylongunknownunitname); }\n"
    "  |                               ^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^\n"
    "  '\n"
    "    api-995.scss 1:31  root stylesheet\n\n";
  SassCompiler* c = compiler_for(source);
  allocation_count = 0;
  fail_after = 1000000;
  sass_compiler_compile(c);
  fail_after = -1;
  const size_t count = allocation_count;
  assert(count < 1000000);
  if (count == 0) std::fputs("SKIP: unit warning sweep found no intercepted allocations on this runtime\n", stderr);
  assert(sass_compiler_get_status(c) == 0);
  assert(std::strcmp(sass_compiler_get_warn_string(c), warning) == 0);
  sass_compiler_render(c);
  assert(sass_compiler_get_status(c) == 0);
  assert(std::strcmp(sass_compiler_get_output_string(c), css) == 0);
  sass_delete_compiler(c);
  for (size_t i = 0; i < count; ++i) {
    c = compiler_for(source);
    const size_t before = failures;
    fail_after = static_cast<long>(i);
    sass_compiler_compile(c);
    fail_after = -1;
    assert(failures == before + 1);
    const int status = sass_compiler_get_status(c);
    assert(status == 0 || status == 2);
    if (status == 0) {
      sass_compiler_render(c);
      assert(sass_compiler_get_status(c) == 0);
      assert(std::strcmp(sass_compiler_get_output_string(c), css) == 0);
    }
    else assert(sass_error_get_status(sass_compiler_get_error(c)) == 2);
    sass_delete_compiler(c);
  }
  c = compiler_for(source);
  sass_compiler_compile(c);
  assert(sass_compiler_get_status(c) == 0);
  assert(std::strcmp(sass_compiler_get_warn_string(c), warning) == 0);
  sass_compiler_render(c);
  assert(sass_compiler_get_status(c) == 0);
  assert(std::strcmp(sass_compiler_get_output_string(c), css) == 0);
  sass_delete_compiler(c);
}

int main(int argc, char** argv)
{
  TEST_BEGIN();
  // Run from an existing directory whose path fills the string capacity to
  // exercise allocation while appending the normalized trailing slash.
  if (argc == 2 && std::strcmp(argv[1], "--pwd-only") == 0) {
    TEST_RUN_SKIP(check_pwd_allocation_failures());
    std::puts("Current-directory allocation cleanup passed");
    return TEST_END();
  }
  TEST_RUN(check_unit_warning_allocation_failures());
  TEST_RUN(check_ambiguous_option_allocation_failures(true));
  TEST_RUN(check_ambiguous_option_allocation_failures(false));
  TEST_RUN(check_lookup_allocation_failures());
  TEST_RUN_SKIP(check_split_allocation_failures());
  TEST_RUN(check_color_helpers());
  TEST_RUN(check_import_list_allocation_failure());
  TEST_RUN_SKIP(check_getopt_secondary_allocation_failure());
  TEST_RUN(check_unwritable_error_stylesheet());
  TEST_RUN_SKIP(check_output_write_failure());
  TEST_RUN(check_diagnostic_allocation_failures(
    "@error 'API failure with enough text to require diagnostic string allocation';", true));
  TEST_RUN(check_diagnostic_allocation_failures(
    "@warn 'API warning with enough text to require diagnostic string allocation'; a { value: 42; }", false));
  std::puts("API 99.5 diagnostic and ownership tests passed");
  return TEST_END();
}
