#include "content_helpers.h"
#include "test.h"
#include <string.h>
#include <sass.h>

static struct SassCompiler* compiler_for(const char* source, enum SassImportSyntax syntax)
{
  struct SassCompiler* compiler = sass_make_compiler();
  struct SassImport* input = test_content_import(source, "parser-input.scss");
  test_case_begin(source);
  assert(compiler && input);
  sass_import_set_syntax(input, syntax);
  sass_compiler_set_suppress_stderr(compiler, 1);
  sass_compiler_set_logger_colors(compiler, 0);
  sass_compiler_set_logger_unicode(compiler, 0);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  return compiler;
}

static void compile(struct SassCompiler* compiler)
{
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
}

static void expect_success(const char* source, enum SassImportSyntax syntax,
  const char* output)
{
  struct SassCompiler* compiler = compiler_for(source, syntax);
  compile(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(strcmp(sass_compiler_get_output_string(compiler), output) == 0);
  sass_delete_compiler(compiler);
  test_case_end();
}

static void expect_warning(const char* source, enum SassImportSyntax syntax,
  const char* output, const char* warning_fragment)
{
  struct SassCompiler* compiler = compiler_for(source, syntax);
  const char* warning;
  compile(compiler);
  warning = sass_compiler_get_warn_string(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(strcmp(sass_compiler_get_output_string(compiler), output) == 0);
  assert(warning && strstr(warning, warning_fragment));
  sass_delete_compiler(compiler);
  test_case_end();
}

static void expect_error(const char* source, enum SassImportSyntax syntax,
  const char* message)
{
  struct SassCompiler* compiler = compiler_for(source, syntax);
  const struct SassError* error;
  compile(compiler);
  error = sass_compiler_get_error(compiler);
  assert(sass_compiler_get_status(compiler) == 1 && error);
  assert(strcmp(sass_error_get_string(error), message) == 0);
  sass_delete_compiler(compiler);
  test_case_end();
}

int main(void)
{
  TEST_BEGIN();
  expect_success("@media (min-width: 1px) and (max-width: 5px) { a { x: y; } }",
    SASS_IMPORT_SCSS,
    "@media (min-width: 1px) and (max-width: 5px) {\n  a {\n    x: y;\n  }\n}\n");
  expect_success("a { value: \\\xF0\x9F\x98\x80; }", SASS_IMPORT_SCSS,
    "@charset \"UTF-8\";\n"
    "a {\n  value: \xF0\x9F\x98\x80;\n}\n");
  expect_success("\xF0\x9F\x98\x80 { x: y; }", SASS_IMPORT_SCSS,
    "@charset \"UTF-8\";\n"
    "\xF0\x9F\x98\x80 {\n  x: y;\n}\n");
  expect_success("a { &-suffix { x: y; } }", SASS_IMPORT_SCSS,
    "a-suffix {\n  x: y;\n}\n");
  expect_success("a { x: 1px-2px; }", SASS_IMPORT_SCSS,
    "a {\n  x: -1px;\n}\n");
  expect_error("@media () { a { x: y; } }", SASS_IMPORT_SCSS, "Expected expression.");
  expect_error("a\\", SASS_IMPORT_SCSS, "Expected escape sequence.");
  expect_error("a\\\nb { x: y; }", SASS_IMPORT_SCSS, "Expected escape sequence.");
  expect_error("@at-root (withoutx: a) { b { x: y; } }", SASS_IMPORT_SCSS,
    "Expected \"with\" or \"without\".");
  expect_error("@at-root (wi\\\nthout: a) { b { x: y; } }",
    SASS_IMPORT_SCSS, "Expected escape sequence.");
  expect_error("a { // silent\n x: y; }", SASS_IMPORT_CSS,
    "Silent comments aren't allowed in plain CSS.");
  expect_success("a { x: calc(1 + 2); }", SASS_IMPORT_CSS,
    "a {\n  x: 3;\n}\n");
  expect_warning("@if true { a { x: y; } } @elseif false { b { x: z; } }",
    SASS_IMPORT_SCSS, "a {\n  x: y;\n}\n", "@elseif is deprecated");
  expect_success("a\n\n  x: y\n\nb\n  x: z\n", SASS_IMPORT_SASS,
    "a {\n  x: y;\n}\n\nb {\n  x: z;\n}\n");
  expect_success("a\n  \\b\n    x: y\n", SASS_IMPORT_SASS,
    "a b {\n  x: y;\n}\n");
  expect_error("  a\n    x: y\n", SASS_IMPORT_SASS,
    "Indenting at the beginning of the document is illegal.");
  return TEST_END();
}
