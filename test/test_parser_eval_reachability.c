#include "content_helpers.h"
#include "test.h"
#include <string.h>
#include <sass.h>

struct State { int mode; int calls; };

static struct SassValue* nested_result(struct SassValue* args,
  struct SassCompiler* compiler, void* cookie)
{
  struct State* state = (struct State*)cookie;
  struct SassValue* map = sass_list_at(args, 0);
  struct SassMapIterator* outer;
  struct SassValue* result;
  (void)compiler;
  assert(sass_value_is_map(map));
  outer = sass_map_make_iterator(map);
  assert(outer && !sass_map_iterator_exhausted(outer));
  if (state->mode == 0) {
    result = sass_map_iterator_get_key(outer);
  } else if (state->mode == 1) {
    struct SassValue* inner = sass_map_iterator_get_value(outer);
    struct SassMapIterator* iterator = sass_map_make_iterator(inner);
    assert(iterator && !sass_map_iterator_exhausted(iterator));
    result = sass_map_iterator_get_value(iterator);
    assert(sass_value_is_number(result) && sass_number_get_value(result) == 21);
    sass_map_delete_iterator(iterator);
  } else {
    result = sass_make_number(42, "");
  }
  ++state->calls;
  sass_map_delete_iterator(outer);
  return result;
}

static struct SassValue* capture_message(struct SassValue* args,
  struct SassCompiler* compiler, void* cookie)
{
  struct State* state = (struct State*)cookie;
  struct SassValue* message = sass_list_at(args, 0);
  (void)compiler;
  assert(sass_value_is_string(message));
  assert(strcmp(sass_string_get_value(message), state->mode == 0 ? "debug" : "error") == 0);
  ++state->calls;
  return message;
}

static struct SassCompiler* compiler_for(const char* source, enum SassImportSyntax syntax)
{
  struct SassCompiler* compiler = sass_make_compiler();
  struct SassImport* input = test_content_import(source, "input.scss");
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

static void test_callback_results(void)
{
  struct State key = {0, 0}, value = {1, 0}, fresh = {2, 0};
  struct SassCompiler* compiler = compiler_for(
    "a { key: key_of((outer: (inner: 21))); value: value_of((outer: (inner: 21))); "
    "fresh: fresh_value((outer: (inner: 21))); }", SASS_IMPORT_SCSS);
  sass_compiler_add_custom_function(compiler, sass_make_function("key_of($map)", nested_result, &key));
  sass_compiler_add_custom_function(compiler, sass_make_function("value_of($map)", nested_result, &value));
  sass_compiler_add_custom_function(compiler, sass_make_function("fresh_value($map)", nested_result, &fresh));
  compile(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(strcmp(sass_compiler_get_output_string(compiler),
    "a {\n  key: outer;\n  value: 21;\n  fresh: 42;\n}\n") == 0);
  assert(key.calls == 1 && value.calls == 1 && fresh.calls == 1);
  sass_delete_compiler(compiler);
}

static void test_message_overrides(void)
{
  struct State debug = {0, 0}, error = {1, 0};
  struct SassCompiler* compiler = compiler_for(
    "@debug debug; @error error; a { x: 1; }", SASS_IMPORT_SCSS);
  sass_compiler_add_custom_function(compiler, sass_make_function("@debug($value)", capture_message, &debug));
  sass_compiler_add_custom_function(compiler, sass_make_function("@error($value)", capture_message, &error));
  compile(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(strcmp(sass_compiler_get_output_string(compiler), "a {\n  x: 1;\n}\n") == 0);
  assert(debug.calls == 1 && error.calls == 1);
  assert(sass_compiler_get_warn_string(compiler) == NULL);
  sass_delete_compiler(compiler);
}

static void test_selector_and_namespace(void)
{
  struct SassCompiler* compiler = compiler_for(
    "@use 'sass:math' as *; a { &:hover {x: div(6, 2)} &::before {x: 2} }", SASS_IMPORT_SCSS);
  compile(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(strcmp(sass_compiler_get_output_string(compiler),
    "a:hover {\n  x: 3;\n}\na::before {\n  x: 2;\n}\n") == 0);
  sass_delete_compiler(compiler);

  compiler = compiler_for("@use 'sass:math'; a { x: math.div(8, 2); }", SASS_IMPORT_SCSS);
  compile(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(strcmp(sass_compiler_get_output_string(compiler), "a {\n  x: 4;\n}\n") == 0);
  sass_delete_compiler(compiler);

  compiler = compiler_for("a { & b { x: y; } }", SASS_IMPORT_CSS);
  compile(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(strcmp(sass_compiler_get_output_string(compiler), "a {\n  & b {\n    x: y;\n  }\n}\n") == 0);
  sass_delete_compiler(compiler);
}

static void test_parser_cases(void)
{
  static const struct {
    enum SassImportSyntax syntax;
    const char* source;
    const char* error;
    const char* output;
  } cases[] = {
    { SASS_IMPORT_SCSS, "a{x:$foo.bar}", "Variable namespaces not supported!", NULL },
    { SASS_IMPORT_SCSS, "a{x:1e+}", "Expected digit.", NULL },
    { SASS_IMPORT_SCSS, "@import \"unterminated", "Expected \".", NULL },
    { SASS_IMPORT_SCSS, "a{x:url(foo}", "expected \"{\".", NULL },
    { SASS_IMPORT_SCSS, "@forward \"sass:math\" with ($x: 1 !foo);", "Invalid flag name.", NULL },
    { SASS_IMPORT_SCSS, "@function f($a...){@return 1} a{x:f(()..., 1...)}",
      "Variable keyword arguments must be a map (was $keywordRest).", NULL },
    { SASS_IMPORT_SCSS, "@mixin f($a...){x:1} a{@include f((1,)..., 1...)}",
      "Variable keyword arguments must be a map (was $keywordRest).", NULL },
    { SASS_IMPORT_SCSS, "@use \"sass:selector\"; a{x:selector.parse(\"a:foo(url(\")}",
      "$selector: expected \")\".", NULL },
    { SASS_IMPORT_SCSS, "a:foo(\"hello\\\r\nworld\") {x:y}", "Expected \".", NULL },
    { SASS_IMPORT_CSS, "a{x:calc(foo.$bar)}", "expected \"{\".", NULL },
    { SASS_IMPORT_CSS, "@import \"x.css\" // comment\n;",
      "Silent comments aren't allowed in plain CSS.", NULL },
    { SASS_IMPORT_CSS, "a {x: +foo}", "Operators aren't allowed in plain CSS.", NULL },
    { SASS_IMPORT_SCSS, "a:url(foo) {x:y}", NULL, "a:url(foo) {\n  x: y;\n}\n" },
    { SASS_IMPORT_SCSS, "a{b::before{x:y}}", NULL, "a b::before {\n  x: y;\n}\n" },
    { SASS_IMPORT_SCSS, "@use \"sass:selector\"; a{x:selector.parse(\"a:foo(url)\")}",
      NULL, "a {\n  x: a:foo(url);\n}\n" },
    { SASS_IMPORT_SCSS, "@use \"sass:selector\"; a{x:selector.parse(\"a:foo(url(a!b))\")}",
      NULL, "a {\n  x: a:foo(url(a!b));\n}\n" },
    { SASS_IMPORT_SASS, "@import url.css\na\n  x: y\n", NULL,
      "@import \"url.css\";\na {\n  x: y;\n}\n" },
    { SASS_IMPORT_SCSS, "a{x:1 u+1?}", NULL, "a {\n  x: 1 u+1?;\n}\n" },
    { SASS_IMPORT_SCSS, "a {--foo: \\75 xx(foo);}", NULL,
      "a {\n  --foo: uxx(foo);\n}\n" },
    { SASS_IMPORT_SCSS, "@use \"sass:ma\\\nth\";a{x:y}", NULL, "a {\n  x: y;\n}\n" }
  };
  size_t i;
  for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
    struct SassCompiler* compiler = compiler_for(cases[i].source, cases[i].syntax);
    compile(compiler);
    if (cases[i].error) {
      const struct SassError* error = sass_compiler_get_error(compiler);
      assert(sass_compiler_get_status(compiler) == 1 && error);
      assert(strcmp(sass_error_get_string(error), cases[i].error) == 0);
    } else {
      assert(sass_compiler_get_status(compiler) == 0);
      assert(strcmp(sass_compiler_get_output_string(compiler), cases[i].output) == 0);
    }
    assert(sass_compiler_get_warn_string(compiler) == NULL);
    sass_delete_compiler(compiler);
  }
}

static void test_if_keyword_rest(void)
{
  struct SassCompiler* compiler = compiler_for(
    "a{x:if((true, 1, 2)..., 1...)}", SASS_IMPORT_SCSS);
  const struct SassError* error;
  const char* warning;
  compile(compiler);
  error = sass_compiler_get_error(compiler);
  warning = sass_compiler_get_warn_string(compiler);
  assert(sass_compiler_get_status(compiler) == 1 && error);
  assert(strcmp(sass_error_get_string(error),
    "Variable keyword arguments must be a map (was $keywordRest).") == 0);
  assert(warning && strstr(warning, "DEPRECATION WARNING [if-function]"));
  sass_delete_compiler(compiler);
}

int main(void)
{
  TEST_BEGIN();
  TEST_RUN(test_callback_results());
  TEST_RUN(test_message_overrides());
  TEST_RUN(test_selector_and_namespace());
  TEST_RUN(test_parser_cases());
  TEST_RUN(test_if_keyword_rest());
  return TEST_END();
}
