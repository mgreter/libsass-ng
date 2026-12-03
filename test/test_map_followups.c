#include "content_helpers.h"
#include <sass.h>

#include "test.h"
#include <stdio.h>
#include <string.h>

struct MapCase {
  const char* expression;
  const char* expected;
};

static void check_case(const struct MapCase* test)
{
  char source[1024];
  char expected[512];
  struct SassCompiler* compiler;
  struct SassImport* input;
  int count = snprintf(source, sizeof source,
    "@use 'sass:map'; @use 'sass:meta'; a { value: meta.inspect(%s); }",
    test->expression);
  assert(count > 0 && (size_t)count < sizeof source);
  count = snprintf(expected, sizeof expected, "a {\n  value: %s;\n}\n", test->expected);
  assert(count > 0 && (size_t)count < sizeof expected);
  compiler = sass_make_compiler();
  input = test_content_import(source, "map-followups.scss");
  assert(compiler && input);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(sass_error_get_status(sass_compiler_get_error(compiler)) == 0);
  assert(strcmp(sass_compiler_get_output_string(compiler), expected) == 0);
  assert(sass_compiler_get_warn_string(compiler) == NULL ||
    sass_compiler_get_warn_string(compiler)[0] == '\0');
  sass_delete_compiler(compiler);
}

int main(void)
{
  static const struct MapCase cases[] = {
    {"map.deep-remove((a: 1, b: 2), a)", "(b: 2)"},
    {"map.deep-remove((a: 1, b: 2), missing)", "(a: 1, b: 2)"},
    {"map.deep-remove((a: (b: (c: 1, d: 2), e: 3), z: 4), a, b, c)", "(a: (b: (d: 2), e: 3), z: 4)"},
    {"map.deep-remove((a: (b: 1)), missing, x)", "(a: (b: 1), missing: null)"},
    {"map.deep-remove((a: (b: 1)), missing, x, y)", "(a: (b: 1))"},
    {"map.deep-remove((a: (b: 1)), a, missing, x)", "(a: (b: 1, missing: null))"},
    {"map.deep-remove((a: (b: 1)), a, missing, x, y)", "(a: (b: 1))"},
    {"map.deep-remove((a: ()), a, x)", "(a: ())"},
    {"map.deep-remove((a: ()), a, x, y)", "(a: (x: null))"},
    {"map.deep-remove((a: ()), a, x, y, z)", "(a: ())"},
    {"map.deep-remove((a: (b: ())), a, b, x)", "(a: (b: ()))"},
    {"map.deep-remove((a: (b: ())), a, b, x, y)", "(a: (b: (x: null)))"},
    {"map.deep-remove((a: (b: ())), a, b, x, y, z)", "(a: (b: ()))"},
    {"map.deep-remove((a: (b: (1, 2))), a, b, x, y)", "(a: (b: (1, 2)))"},
    {"map.deep-remove((a: 7), a, x, y)", "(a: 7)"},
    {"map.deep-remove((a: (b: 7)), a, b, x, y)", "(a: (b: 7))"},
    {"map.deep-remove((a: (b: 1, c: 2)), a, b)", "(a: (c: 2))"},
    {"map.deep-remove((a: (b: 1, c: 2)), a, b, c)", "(a: (b: 1, c: 2))"},
    {"map.deep-remove((a: 1), a, (x, y)...)", "(a: 1)"},
    {"map.deep-remove((a: (b: (c: 1))), a, (b, c)...)", "(a: (b: ()))"},
    {"map.deep-remove((null: (false: (1: 2))), null, false, 1)", "(null: (false: ()))"}
  };
  size_t index;
  TEST_BEGIN();
  for (index = 0; index < sizeof cases / sizeof cases[0]; ++index) {
    TEST_CASE(cases[index].expression, check_case(&cases[index]));
  }
  return TEST_END();
}
