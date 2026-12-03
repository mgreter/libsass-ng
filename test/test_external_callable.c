#include "content_helpers.h"
#include "test.h"
#include <stdbool.h>
#include <string.h>
#include <sass.h>

enum CallbackResult {
  CALLBACK_NUMBER,
  CALLBACK_NULL,
  CALLBACK_ERROR,
  CALLBACK_WARNING
};

struct CallbackState {
  enum CallbackResult result;
  int calls;
  bool saw_expected_argument;
};

static struct SassValue* record_call(
  struct SassValue* args,
  struct SassCompiler* compiler,
  void* cookie)
{
  struct CallbackState* state = (struct CallbackState*)cookie;
  struct SassValue* argument;
  (void)compiler;

  assert(state != NULL);
  assert(sass_value_is_list(args));
  assert(sass_list_get_size(args) == 1);
  argument = sass_list_at(args, 0);
  assert(sass_value_is_number(argument));
  state->saw_expected_argument = sass_number_get_value(argument) == 3;
  ++state->calls;

  switch (state->result) {
    case CALLBACK_NUMBER:
      return sass_make_number(7, "px");
    case CALLBACK_NULL:
      return NULL;
    case CALLBACK_ERROR:
      return test_error("C callback failed");
    case CALLBACK_WARNING:
      return test_warning("C callback warning");
  }
  assert(false);
  return NULL;
}

static void check_case(
  const char* signature,
  const char* source,
  enum CallbackResult result,
  int expected_status,
  const char* expected_output,
  const char* expected_message)
{
  struct SassCompiler* compiler = sass_make_compiler();
  struct CallbackState state = { result, 0, false };
  struct SassFunction* function;
  struct SassImport* input;

  assert(compiler != NULL);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  function = sass_make_function(signature, record_call, &state);
  assert(function != NULL);
  sass_compiler_add_custom_function(compiler, function);
  assert(sass_compiler_get_status(compiler) == 0);

  input = test_content_import(source, "test.scss");
  assert(input != NULL);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);

  assert(sass_compiler_get_status(compiler) == expected_status);
  assert(state.calls == 1);
  assert(state.saw_expected_argument);
  if (expected_output != NULL) {
    const char* output = sass_compiler_get_output_string(compiler);
    assert(output != NULL);
    assert(strcmp(output, expected_output) == 0);
  }
  if (expected_message != NULL) {
    const char* message;
    if (expected_status == 0)
      message = sass_compiler_get_warn_string(compiler);
    else
      message = sass_error_get_string(sass_compiler_get_error(compiler));
    assert(message != NULL);
    assert(strstr(message, expected_message) != NULL);
  }
  sass_delete_compiler(compiler);
}

int main(void)
{
  TEST_BEGIN();
  TEST_CASE("callback returns number", check_case("c_number($value)", "a { x: c_number(3); }",
    CALLBACK_NUMBER, 0, "a {\n  x: 7px;\n}\n", NULL));
  TEST_CASE("callback returns warning", check_case("c_warning($value)", "a { x: c_warning(3); y: 1; }",
    CALLBACK_WARNING, 0, "a {\n  y: 1;\n}\n",
    "C-API function c_warning: C callback warning"));
  TEST_CASE("callback returns error", check_case("c_error($value)", "a { x: c_error(3); }",
    CALLBACK_ERROR, 1, NULL,
    "C-API function c_error: C callback failed"));
  TEST_CASE("callback returns null", check_case("c_null($value)", "a { x: c_null(3); }",
    CALLBACK_NULL, 1, NULL, "Function finished without @return."));
  return TEST_END();
}
