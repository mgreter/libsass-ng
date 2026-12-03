#include <sass.h>

#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

struct CallbackState {
  SassCompiler* compiler;
  std::vector<std::string> calls;
};

static SassValue* record_call(SassValue* args, SassCompiler* compiler, void* cookie)
{
  CallbackState* state = static_cast<CallbackState*>(cookie);
  assert(state && state->compiler == compiler);
  assert(sass_value_is_list(args));
  std::string arguments;
  for (size_t i = 0; i < sass_list_get_size(args); ++i) {
    if (i) arguments += " | ";
    SassValue* value = sass_value_stringify(sass_list_at(args, i), false, 10);
    assert(value && sass_value_is_string(value));
    arguments += sass_string_get_value(value);
    sass_delete_value(value);
  }
  state->calls.push_back(arguments);
  return sass_make_number(42, "px");
}

static void check_valid(const char* signature, const char* source,
  const char* expected_css, const std::vector<std::string>& expected_calls)
{
  SassCompiler* compiler = sass_make_compiler();
  CallbackState state = { compiler, {} };
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  SassFunction* function = sass_make_function(signature, record_call, &state);
  assert(function);
  sass_compiler_add_custom_function(compiler, function);
  if (sass_compiler_get_status(compiler) != 0)
    std::fprintf(stderr, "%s: %s\n", signature,
      sass_error_get_string(sass_compiler_get_error(compiler)));
  assert(sass_compiler_get_status(compiler) == 0);
  SassImport* input = sass_make_content_import(source, "test.scss");
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  if (sass_compiler_get_status(compiler) != 0)
    std::fprintf(stderr, "%s: %s\n", signature,
      sass_error_get_string(sass_compiler_get_error(compiler)));
  assert(sass_compiler_get_status(compiler) == 0);
  const char* output = sass_compiler_get_output_string(compiler);
  if (!output || std::strcmp(output, expected_css) != 0)
    std::fprintf(stderr, "%s output: %s\n", signature, output ? output : "(null)");
  assert(output && std::strcmp(output, expected_css) == 0);
  assert(state.calls == expected_calls);
  sass_delete_compiler(compiler);
}

static void check_invalid(const char* signature, const char* message, size_t column)
{
  SassCompiler* compiler = sass_make_compiler();
  CallbackState state = { compiler, {} };
  sass_compiler_set_suppress_stderr(compiler, true);
  SassFunction* function = sass_make_function(signature, record_call, &state);
  assert(function);
  sass_compiler_add_custom_function(compiler, function);
  assert(sass_compiler_get_status(compiler) != 0);
  const SassError* error = sass_compiler_get_error(compiler);
  const char* actual = sass_error_get_string(error);
  if (!actual || std::strcmp(actual, message) != 0)
    std::fprintf(stderr, "%s error: %s\n", signature, actual ? actual : "(null)");
  assert(actual && std::strcmp(actual, message) == 0);
  assert(std::strcmp(sass_error_get_path(error), "sass://signature") == 0);
  assert(sass_error_get_line(error) == 1);
  assert(sass_error_get_column(error) == column);
  assert(state.calls.empty());
  sass_delete_compiler(compiler);
}

int main()
{
  check_valid("answer()", "a { x: answer(); }",
    "a {\n  x: 42px;\n}\n", { "" });
  check_valid("my_function($a, $b: 7)",
    "a { x: my-function(2); y: my-function($b: 3, $a: 1); }",
    "a {\n  x: 42px;\n  y: 42px;\n}\n", { "2 | 7", "1 | 3" });
  check_valid("collect($a, $rest...)", "a { x: collect(1, 2, 3); }",
    "a {\n  x: 42px;\n}\n", { "1 | 2, 3" });
  check_valid("trailing($a, )", "a { x: trailing(5); }",
    "a {\n  x: 42px;\n}\n", { "5" });
  check_valid("@warn($value)", "@warn hi; a { x: 1; }",
    "a {\n  x: 1;\n}\n", { "hi" });

  check_invalid("foo() trailing", "expected selector.", 6);
  check_invalid("foo() ", "expected selector.", 6);
  check_invalid(" foo()", "Expected identifier.", 1);
  check_invalid("foo", "expected \"(\".", 4);
  check_invalid("foo(a)", "expected \")\".", 5);
  check_invalid("foo($a:)", "Expected expression.", 8);
  check_invalid("foo($a..)", "expected \".\".", 9);
  check_invalid("foo($a, $a)", "Duplicate parameter.", 5);
  check_invalid("foo($a, $a...)", "Duplicate parameter.", 5);
}
