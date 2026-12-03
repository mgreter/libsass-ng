#include "content_helpers.h"
#include "test.h"
#include <math.h>
#include <stdbool.h>
#include <string.h>
#include <sass.h>

static struct SassCompiler* new_compiler(void)
{
  struct SassCompiler* compiler = sass_make_compiler();
  assert(compiler != NULL);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_logger_colors(compiler, false);
  sass_compiler_set_logger_unicode(compiler, false);
  return compiler;
}

static void check_error(struct SassCompiler* compiler, const char* text)
{
  const struct SassError* error = sass_compiler_get_error(compiler);
  assert(sass_compiler_get_status(compiler) != 0);
  assert(error != NULL);
  assert(strstr(sass_error_get_string(error), text) != NULL);
}

static void ignore_option(struct SassGetOpt* parser, union SassOptionValue value)
{
  (void)parser;
  (void)value;
}

static int argument_calls;
static void record_argument(struct SassGetOpt* parser, const char* value)
{
  (void)parser;
  assert(strcmp(value, "input-value") == 0);
  ++argument_calls;
}

static void check_registered_arguments(void)
{
  struct SassCompiler* compiler = new_compiler();
  struct SassGetOpt* parser = sass_make_getopt(compiler);
  assert(parser != NULL);
  argument_calls = 0;
  sass_getopt_register_argument(parser, false, "INPUT", record_argument);
  sass_getopt_parse(parser, "input-value");
  sass_delete_getopt(parser);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(argument_calls == 1);
  sass_delete_compiler(compiler);

  compiler = new_compiler();
  parser = sass_make_getopt(compiler);
  assert(parser != NULL);
  sass_getopt_register_argument(parser, false, "INPUT", record_argument);
  sass_delete_getopt(parser);
  check_error(compiler, "missing required argument 'INPUT'");
  sass_delete_compiler(compiler);
}

static void check_ambiguous_options(void)
{
  static const char* const args[] = { "--col", "--no-col", "-x" };
  static const char* const messages[] = {
    "option '--col' is ambiguous", "option '--no-col' is ambiguous",
    "option '-x' is ambiguous1"
  };
  size_t i;
  for (i = 0; i < sizeof(args) / sizeof(args[0]); ++i) {
    struct SassCompiler* compiler = new_compiler();
    struct SassGetOpt* parser = sass_make_getopt(compiler);
    assert(parser != NULL);
    sass_getopt_register_option(parser, 'x', "color", "", true, NULL, false, NULL, NULL, ignore_option);
    sass_getopt_register_option(parser, 'x', "collect", "", true, NULL, false, NULL, NULL, ignore_option);
    sass_getopt_parse(parser, args[i]);
    sass_delete_getopt(parser);
    check_error(compiler, messages[i]);
    sass_delete_compiler(compiler);
  }
}

static void check_default_options(void)
{
  struct SassCompiler* compiler = new_compiler();
  struct SassGetOpt* parser = sass_make_getopt(compiler);
  assert(parser != NULL);
  sass_getopt_populate_options(parser);
  sass_getopt_parse(parser, "--term-unicode");
  sass_getopt_parse(parser, "--no-term-unicode");
  sass_getopt_parse(parser, "--plugin-path=");
  sass_delete_getopt(parser);
  assert(sass_compiler_get_status(compiler) == 0);
  sass_compiler_load_plugins(compiler, NULL);
  sass_compiler_load_plugins(compiler, "");
  sass_compiler_load_plugins(compiler, "test_public_api_failures_missing_plugins_94f6");
  assert(sass_compiler_get_status(compiler) == 0);
  sass_delete_compiler(compiler);
}

static void set_input(struct SassCompiler* compiler, const char* source, const char* path)
{
  struct SassImport* input = test_content_import(source, path);
  assert(input != NULL);
  sass_import_set_syntax(input, SASS_IMPORT_SCSS);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
}

static void check_sourcemap_path(const char* path, const char* expected)
{
  struct SassCompiler* compiler = new_compiler();
  const char* map;
  set_input(compiler, "a { color: red; }", path);
  sass_compiler_set_output_path(compiler, "");
  sass_compiler_set_srcmap_mode(compiler, SASS_SRCMAP_CREATE);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  map = sass_compiler_get_srcmap_string(compiler);
  assert(map != NULL);
  assert(strstr(map, expected) != NULL);
  sass_delete_compiler(compiler);
}

static void check_sourcemap_file_url(void)
{
  struct SassCompiler* compiler = new_compiler();
  const char* map;
  set_input(compiler, "a { color: red; }", "/virtual/source.scss");
  sass_compiler_set_srcmap_mode(compiler, SASS_SRCMAP_CREATE);
  sass_compiler_set_srcmap_file_urls(compiler, true);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  map = sass_compiler_get_srcmap_string(compiler);
  assert(map != NULL && strstr(map, "file:///virtual/source.scss") != NULL);
  sass_delete_compiler(compiler);
}

static void check_file_errors(void)
{
  struct SassCompiler* compiler = new_compiler();
  struct SassImport* input = sass_make_file_import("test_public_api_failures_missing_94f6.scss");
  assert(input != NULL);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  check_error(compiler, "File not found or unreadable");
  sass_delete_compiler(compiler);

  compiler = new_compiler();
  input = sass_make_file_import("");
  assert(input != NULL);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  check_error(compiler, "No file path given to be loaded.");
  sass_delete_compiler(compiler);

  compiler = new_compiler();
  input = test_content_import("a { color: red; }", "entry.unknown");
  assert(input != NULL);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  check_error(compiler, "Can't find stylesheet to import.");
  sass_delete_compiler(compiler);

  compiler = new_compiler();
  set_input(compiler, "a { color: red; }", "input.scss");
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  sass_compiler_set_output_path(compiler, ".");
  sass_compiler_write_output(compiler);
  check_error(compiler, "Error opening output file");
  sass_delete_compiler(compiler);
}

static struct SassImportList* bad_import(const char* url, struct SassImporter* importer,
  struct SassCompiler* compiler)
{
  struct SassImportList* list = sass_make_import_list();
  struct SassImport* import = test_owned_import(url, "virtual.scss", NULL, NULL, SASS_IMPORT_SCSS);
  (void)importer;
  (void)compiler;
  assert(list != NULL && import != NULL);
  test_import_error(import, "bad/path \xc3\xa9 \xff");
  sass_import_list_push(list, import);
  return list;
}

static int import_calls;
static struct SassImportList* shared_import(const char* url, struct SassImporter* importer,
  struct SassCompiler* compiler)
{
  struct SassImportList* list = sass_make_import_list();
  struct SassImport* import = test_owned_import(url, "virtual/shared.scss",
    sass_copy_c_string(".from-import { color: red; }"), NULL, SASS_IMPORT_SCSS);
  char* found;
  (void)importer;
  assert(list != NULL && import != NULL);
  found = sass_compiler_find_file("test_public_api_failures_missing_94f6.scss", compiler);
  assert(found == NULL);
  ++import_calls;
  sass_import_list_push(list, import);
  return list;
}

static void check_repeated_custom_import(void)
{
  struct SassCompiler* compiler = new_compiler();
  struct SassImporter* importer = sass_make_importer(shared_import, 0, NULL);
  const char* output;
  assert(importer != NULL);
  import_calls = 0;
  set_input(compiler, "@import 'shared'; @import 'shared';", "input.scss");
  sass_compiler_add_custom_importer(compiler, importer);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(import_calls == 2);
  output = sass_compiler_get_output_string(compiler);
  assert(output != NULL && strstr(output, ".from-import") != NULL);
  assert(strstr(strstr(output, ".from-import") + 1, ".from-import") != NULL);
  sass_delete_compiler(compiler);
}

static void check_error_css_invalid_utf8(void)
{
  struct SassCompiler* compiler = new_compiler();
  struct SassImporter* importer = sass_make_importer(bad_import, 0, NULL);
  char* css;
  assert(importer != NULL);
  set_input(compiler, "@import 'bad';", "input.scss");
  sass_compiler_add_custom_importer(compiler, importer);
  sass_compiler_parse(compiler);
  check_error(compiler, "bad/path");
  css = sass_error_get_css(sass_compiler_get_error(compiler));
  assert(css != NULL);
  assert(strstr(css, "bad/path") != NULL);
  assert(strstr(css, "\\e9 ") != NULL);
  assert(strstr(css, "\\fffd ") != NULL);
  sass_free_c_string(css);
  sass_delete_compiler(compiler);
}

static void check_value_accessors(void)
{
  struct SassValue* map = sass_make_map();
  struct SassValue* list = sass_make_list(SASS_COMMA, false);
  struct SassValue* number = sass_make_number(42, "px");
  struct SassValue* borrowed;
  assert(map != NULL && list != NULL && number != NULL);
  assert(sass_value_is_map(map));
  assert(!sass_value_is_map(list));
  sass_list_push(list, number);
  sass_delete_value(number);
  borrowed = sass_list_get_value(list, 0);
  assert(borrowed != NULL && sass_number_get_value(borrowed) == 42);
  assert(sass_list_get_value(list, 1) == NULL);
  sass_delete_value(list);
  sass_delete_value(map);
  assert(libsass_language_version() != NULL && *libsass_language_version() != '\0');
}

static struct SassValue* warn_function(struct SassValue* arguments,
  struct SassCompiler* compiler, void* cookie)
{
  (void)arguments;
  (void)compiler;
  (void)cookie;
  return test_warning("custom warning marker");
}

static void check_colored_warnings(void)
{
  struct SassCompiler* compiler = new_compiler();
  struct SassFunction* function = sass_make_function("warn-value()", warn_function, NULL);
  const char* warnings;
  assert(function != NULL);
  sass_compiler_set_logger_colors(compiler, true);
  sass_compiler_add_custom_function(compiler, function);
  set_input(compiler, "@warn 'rule warning'; a { x: warn-value(); y: (1/2); }", "warning.scss");
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  warnings = sass_compiler_get_warn_string(compiler);
  assert(warnings != NULL);
  assert(strstr(warnings, "rule warning") != NULL);
  assert(strstr(warnings, "custom warning marker") != NULL);
  assert(strstr(warnings, "slash-div") != NULL);
  assert(strstr(warnings, "\x1b[") != NULL);
  sass_delete_compiler(compiler);
}

static void check_nan_stringify(void)
{
  struct SassValue* number = sass_make_number(NAN, "px");
  struct SassValue* text;
  assert(number != NULL);
  text = sass_value_stringify(number, false, 5);
  assert(text != NULL && sass_value_is_string(text));
  assert(strcmp(sass_string_get_value(text), "calc(NaN * 1px)") == 0);
  sass_delete_value(text);
  sass_delete_value(number);
}

static void check_deep_value_stringify(void)
{
  struct SassValue* value = sass_make_number(1, "");
  struct SassValue* text;
  size_t i;
  assert(value != NULL);
  for (i = 0; i < 520; ++i) {
    struct SassValue* outer = sass_make_list(SASS_COMMA, false);
    assert(outer != NULL);
    sass_list_push(outer, value);
    sass_delete_value(value);
    value = outer;
  }
  text = sass_value_stringify(value, false, 10);
  assert(text != NULL && sass_value_is_error(text));
  assert(strstr(sass_error_get_message(text), "Too deep recursion detected") != NULL);
  sass_delete_value(text);
  sass_delete_value(value);

  value = sass_make_number(7, "px");
  assert(value != NULL);
  text = sass_value_stringify(value, false, 10);
  assert(text != NULL && sass_value_is_string(text));
  assert(strcmp(sass_string_get_value(text), "7px") == 0);
  sass_delete_value(text);
  sass_delete_value(value);
}

static void check_empty_lookup(void)
{
  struct SassCompiler* compiler = new_compiler();
  char* result;
  sass_compiler_add_include_paths(compiler, ".");
  result = sass_compiler_find_file("", compiler);
  assert(result == NULL);
  sass_delete_compiler(compiler);
}

static void check_long_error_span(void)
{
  struct SassCompiler* compiler = new_compiler();
  char source[400];
  const struct SassError* error;
  memcpy(source, "a { value: $", 12);
  memset(source + 12, 'x', 350);
  memcpy(source + 362, "; }", 4);
  set_input(compiler, source, "long-span.scss");
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  check_error(compiler, "Undefined variable");
  error = sass_compiler_get_error(compiler);
  assert(strstr(sass_error_get_formatted(error), "long-span.scss") != NULL);
  assert(strstr(sass_error_get_formatted(error), "...") != NULL);
  sass_delete_compiler(compiler);
}

static void check_non_css_values(void)
{
  static const struct {
    const char* source;
    const char* message;
  } cases[] = {
    { "@use 'sass:meta'; @mixin foo {} a { value: meta.get-mixin('foo'); }",
      "get-mixin(\"foo\") isn't a valid CSS value." },
    { "@use 'sass:meta'; @use 'sass:math'; a { value: meta.get-module('math'); }",
      "get-module(\"math\") isn't a valid CSS value." }
  };
  size_t i;
  for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
    struct SassCompiler* compiler = new_compiler();
    const struct SassError* error;
    set_input(compiler, cases[i].source, "non-css.scss");
    sass_compiler_parse(compiler);
    sass_compiler_compile(compiler);
    sass_compiler_render(compiler);
    check_error(compiler, cases[i].message);
    error = sass_compiler_get_error(compiler);
    assert(strcmp(sass_error_get_string(error), cases[i].message) == 0);
    sass_delete_compiler(compiler);
  }
}

int main(void)
{
  TEST_BEGIN();
  TEST_RUN(check_registered_arguments());
  TEST_RUN(check_ambiguous_options());
  TEST_RUN(check_default_options());
  TEST_RUN(check_sourcemap_path("entry.scss", "entry.css"));
  TEST_RUN(check_sourcemap_path("entry", "entry.css"));
  TEST_RUN(check_sourcemap_path(NULL, "stream://stdout"));
  TEST_RUN(check_sourcemap_file_url());
  TEST_RUN(check_file_errors());
  TEST_RUN(check_repeated_custom_import());
  TEST_RUN(check_error_css_invalid_utf8());
  TEST_RUN(check_value_accessors());
  TEST_RUN(check_colored_warnings());
  TEST_RUN(check_nan_stringify());
  TEST_RUN(check_deep_value_stringify());
  TEST_RUN(check_empty_lookup());
  TEST_RUN(check_long_error_span());
  TEST_RUN(check_non_css_values());
  return TEST_END();
}
