#include "content_helpers.h"
#include "test.h"
#include <stddef.h>
#include <string.h>
#include <sass.h>

struct CompilerCase {
  enum SassImportSyntax syntax;
  const char* source;
  const char* message;
  const char* css;
  size_t line;
};

static void check_case(const struct CompilerCase* test)
{
  struct SassCompiler* compiler = sass_make_compiler();
  struct SassImport* input = test_content_import(test->source, "input.scss");
  const struct SassError* error;
  const char* output;
  int status;

  assert(compiler != NULL && input != NULL);
  sass_import_set_syntax(input, test->syntax);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_logger_colors(compiler, false);
  sass_compiler_set_logger_unicode(compiler, false);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);

  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  status = sass_compiler_get_status(compiler);
  error = sass_compiler_get_error(compiler);
  output = sass_compiler_get_output_string(compiler);
  assert(sass_compiler_get_warn_string(compiler) == NULL);

  if (test->message != NULL) {
    assert(status == 1);
    assert(error != NULL);
    assert(sass_error_get_status(error) == status);
    assert(strcmp(sass_error_get_string(error), test->message) == 0);
    assert(strcmp(sass_error_get_path(error), "input.scss") == 0);
    assert(sass_error_get_line(error) == test->line);
    assert(sass_error_get_column(error) > 0);
    assert(strstr(sass_error_get_formatted(error), test->message) != NULL);
    assert(output == NULL || output[0] == '\0');
  }
  else {
    assert(status == 0);
    assert(output != NULL && strcmp(output, test->css) == 0);
  }

  sass_delete_compiler(compiler);
}

int main(void)
{
  static const struct CompilerCase cases[] = {
    { SASS_IMPORT_SCSS, "/foo;", "expected \"{\".", NULL, 1 },
    { SASS_IMPORT_SCSS, ".a { /foo; }", "expected \"{\".", NULL, 1 },
    { SASS_IMPORT_SCSS, ".a { font: { @else { size: 2px; } } }",
      "This at-rule is not allowed here.", NULL, 1 },
    { SASS_IMPORT_SCSS, "@function f() { @else { @return 1; } }",
      "This at-rule is not allowed here.", NULL, 1 },
    { SASS_IMPORT_SCSS, "$x: 1 !foo;", "Invalid flag name.", NULL, 1 },
    { SASS_IMPORT_SCSS, "$x: 1 !default !foo;", "Invalid flag name.", NULL, 1 },
    { SASS_IMPORT_SCSS, "@-moz-document unknown(\"x\") { a { color: red; } }",
      "Invalid function name.", NULL, 1 },
    { SASS_IMPORT_SASS, "/foo\n  color: red\n", "expected selector.", NULL, 1 },
    { SASS_IMPORT_SASS, "// first\n    nested comment\na\n  x: y\n",
      NULL, "a {\n  x: y;\n}\n", 0 },
    { SASS_IMPORT_SASS, "// hi\r    nested\ra\r  x: y\r",
      NULL, "a {\n  x: y;\n}\n", 0 },
    { SASS_IMPORT_SASS, "/* first */\n\n  next\na\n  x: y\n",
      "Unexpected text after end of comment", NULL, 3 },
    { SASS_IMPORT_CSS, "a { color: red; // hi\n}",
      "Silent comments aren't allowed in plain CSS.", NULL, 1 },
    { SASS_IMPORT_CSS, "a { /foo; }", "expected \"{\".", NULL, 1 }
  };
  size_t i;
  TEST_BEGIN();
  for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
    TEST_CASE(cases[i].source, check_case(&cases[i]));
  return TEST_END();
}
