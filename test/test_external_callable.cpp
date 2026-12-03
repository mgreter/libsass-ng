#include "content_helpers.h"
#include <sass.h>

#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

enum CallbackResult {
  CALLBACK_NUMBER,
  CALLBACK_NULL,
  CALLBACK_SASS_NULL,
  CALLBACK_ERROR,
  CALLBACK_WARNING
};

struct CallbackState {
  SassCompiler* compiler;
  std::vector<std::string> calls;
  CallbackResult result;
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
  switch (state->result) {
    case CALLBACK_NUMBER: return sass_make_number(42, "px");
    case CALLBACK_NULL: return nullptr;
    case CALLBACK_SASS_NULL: return sass_make_null();
    case CALLBACK_ERROR: {
      SassValue* error = test_error("callback failed");
      assert(sass_value_is_error(error));
      assert(std::strcmp(sass_error_get_message(error), "callback failed") == 0);
      return error;
    }
    case CALLBACK_WARNING: {
      SassValue* warning = test_warning("callback warning");
      assert(sass_value_is_warning(warning));
      assert(std::strcmp(sass_warning_get_message(warning), "callback warning") == 0);
      return warning;
    }
  }
  assert(false);
  return nullptr;
}

static void check_valid(const char* signature, const char* source,
  const char* expected_css, const std::vector<std::string>& expected_calls,
  CallbackResult result = CALLBACK_NUMBER, const char* expected_warning = nullptr)
{
  SassCompiler* compiler = sass_make_compiler();
  CallbackState state = { compiler, {}, result };
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  SassFunction* function = sass_make_function(signature, record_call, &state);
  assert(function);
  sass_compiler_add_custom_function(compiler, function);
  if (sass_compiler_get_status(compiler) != 0)
    std::fprintf(stderr, "%s: %s\n", signature,
      sass_error_get_string(sass_compiler_get_error(compiler)));
  assert(sass_compiler_get_status(compiler) == 0);
  SassImport* input = test_content_import(source, "test.scss");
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
  if (expected_warning) {
    const char* warning = sass_compiler_get_warn_string(compiler);
    if (!warning || !std::strstr(warning, expected_warning))
      std::fprintf(stderr, "%s warning: %s\n", signature,
        warning ? warning : "(null)");
    assert(warning && std::strstr(warning, expected_warning));
  }
  sass_delete_compiler(compiler);
}

static void check_callback_failure(const char* signature, const char* source,
  CallbackResult result, const char* expected_error,
  const std::vector<std::string>& expected_calls)
{
  SassCompiler* compiler = sass_make_compiler();
  CallbackState state = { compiler, {}, result };
  sass_compiler_set_suppress_stderr(compiler, true);
  SassFunction* function = sass_make_function(signature, record_call, &state);
  assert(function);
  sass_compiler_add_custom_function(compiler, function);
  SassImport* input = test_content_import(source, "test.scss");
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) != 0);
  const char* error = sass_error_get_string(sass_compiler_get_error(compiler));
  if (!error || !std::strstr(error, expected_error))
    std::fprintf(stderr, "%s error: %s\n", signature,
      error ? error : "(null)");
  assert(error && std::strstr(error, expected_error));
  if (state.calls != expected_calls) {
    for (const std::string& call : state.calls)
      std::fprintf(stderr, "%s callback arguments: %s\n", signature, call.c_str());
  }
  assert(state.calls == expected_calls);
  sass_delete_compiler(compiler);
}

static void check_invalid(const char* signature, const char* message, size_t column)
{
  SassCompiler* compiler = sass_make_compiler();
  CallbackState state = { compiler, {}, CALLBACK_NUMBER };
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
  TEST_BEGIN();
  TEST_CASE("valid callback results and warning behavior", [&] {
    check_valid("answer()", "a { x: answer(); }",
      "a {\n  x: 42px;\n}\n", { "" });
    check_valid("my_function($a, $b: 7)",
      "a { x: my-function(2); y: my-function($b: 3, $a: 1); }",
      "a {\n  x: 42px;\n  y: 42px;\n}\n", { "2 | 7", "1 | 3" });
    check_valid("defaults($a: first, $b: second)",
      "a { x: defaults($b: supplied); }",
      "a {\n  x: 42px;\n}\n", { "first | supplied" });
    check_valid("collect($a, $rest...)", "a { x: collect(1, 2, 3); }",
      "a {\n  x: 42px;\n}\n", { "1 | 2, 3" });
    check_valid("trailing($a, )", "a { x: trailing(5); }",
      "a {\n  x: 42px;\n}\n", { "5" });
    check_valid("@warn($value)", "@warn hi; a { x: 1; }",
      "a {\n  x: 1;\n}\n", { "hi" });
    check_valid("null_value($value)", "a { x: null-value(3); y: 1; }",
      "a {\n  y: 1;\n}\n", { "3" }, CALLBACK_SASS_NULL);
    check_valid("warning_call($value)", "a { x: warning-call(3); y: 1; }",
      "a {\n  y: 1;\n}\n", { "3" }, CALLBACK_WARNING,
      "C-API function warning_call: callback warning");
    check_valid("nested_warning($value)",
      "a { x: prefix-#{nested-warning(3)}; }",
      "a {\n  x: prefix-;\n}\n", { "3" }, CALLBACK_WARNING,
      "C-API function nested_warning: callback warning");
  });
  TEST_CASE("callback failures and argument diagnostics", [&] {
    check_callback_failure("null_call($value)", "a { x: null-call(3); }",
      CALLBACK_NULL, "Function finished without @return.", { "3" });
    check_callback_failure("error_call($value)", "a { x: error-call(3); }",
      CALLBACK_ERROR, "C-API function error_call: callback failed", { "3" });
    check_callback_failure("required($a, $b)", "a { x: required(1); }",
      CALLBACK_NUMBER, "Missing argument $b.", {});
    check_callback_failure("single($a)", "a { x: single(1, 2); }",
      CALLBACK_NUMBER, "Only 1 argument allowed, but 2 were passed.", {});
    check_callback_failure("rest($a, $rest...)",
      "a { x: rest(1, $extra: 2); }", CALLBACK_NUMBER,
      "No parameter named $extra.", { "1 | ()" });
  });
  TEST_CASE("malformed external callable signatures", [&] {
    check_invalid("foo() trailing", "expected selector.", 6);
    check_invalid("foo() ", "expected selector.", 6);
    check_invalid(" foo()", "Expected identifier.", 1);
    check_invalid("foo", "expected \"(\".", 4);
    check_invalid("foo(a)", "expected \")\".", 5);
    check_invalid("foo($a:)", "Expected expression.", 8);
    check_invalid("foo($a..)", "expected \".\".", 9);
    check_invalid("foo($a, $a)", "Duplicate parameter.", 5);
    check_invalid("foo($a, $a...)", "Duplicate parameter.", 5);
  });
  return TEST_END();
}
