# Custom function example

This example registers `double-px($value)`. It accepts a Sass number, doubles its numeric component, and retains its unit. Invalid input returns a Sass error value.

```c
#include <stdio.h>
#include <string.h>
#include <sass/compiler.h>
#include <sass/error.h>
#include <sass/function.h>
#include <sass/import.h>
#include <sass/values.h>

static struct SassValue* make_error(const char* message)
{
  struct SassValue* value = NULL;
  if (sass_make_error_copy(message, strlen(message), &value) != SASS_CONTENT_OK)
    return NULL;
  return value;
}

static struct SassValue* double_px(struct SassValue* arguments,
  struct SassCompiler* compiler, void* cookie)
{
  (void)compiler;
  (void)cookie;

  struct SassValue* value = sass_list_at(arguments, 0); /* borrowed */
  if (!value || !sass_value_is_number(value))
    return make_error("double-px() expects a number");

  return sass_make_number(
    2 * sass_number_get_value(value), sass_number_get_unit(value));
}

static void report_compiler_messages(struct SassCompiler* compiler)
{
  const char* warnings = sass_compiler_get_warn_string(compiler);
  if (warnings && warnings[0])
    fprintf(stderr, "LibSass warnings:\n%s", warnings);

  if (sass_compiler_get_status(compiler) != 0) {
    const struct SassError* error = sass_compiler_get_error(compiler);
    const char* message = error ? sass_error_get_string(error) : NULL;
    fprintf(stderr, "LibSass error: %s\n", message ? message : "unknown compiler error");
  }
}

int main(void)
{
  struct SassCompiler* compiler = sass_make_compiler();
  if (!compiler) {
    fputs("Could not create LibSass compiler\n", stderr);
    return 1;
  }
  sass_compiler_set_suppress_stderr(compiler, true);

  struct SassFunction* function =
    sass_make_function("double-px($value)", double_px, NULL);
  if (!function) {
    fputs("Could not create custom function\n", stderr);
    sass_delete_compiler(compiler);
    return 1;
  }
  sass_compiler_add_custom_function(compiler, function);
  if (sass_compiler_get_status(compiler) != 0) {
    report_compiler_messages(compiler);
    sass_delete_compiler(compiler);
    return 1;
  }

  const char source[] = "a { width: double-px(21px); }";
  struct SassImport* input = NULL;
  if (sass_make_content_import_copy(source, sizeof(source) - 1,
      "entry.scss", &input) != SASS_CONTENT_OK) {
    fputs("Could not create entry-point import\n", stderr);
    sass_delete_compiler(compiler);
    return 1;
  }
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input); /* compiler retained its own reference */

  sass_compiler_parse(compiler);
  int status = sass_compiler_get_status(compiler);
  if (status == 0) {
    sass_compiler_compile(compiler);
    status = sass_compiler_get_status(compiler);
  }
  if (status == 0) {
    sass_compiler_render(compiler);
    status = sass_compiler_get_status(compiler);
  }

  report_compiler_messages(compiler);
  if (status == 0)
    fputs(sass_compiler_get_output_string(compiler), stdout);

  sass_delete_compiler(compiler);
  return status;
}
```

On success, the output contains `width: 42px`. Link the program against LibSass and compile with its public include directory; use the library name and linker options for your installation. The compiler owns the registered function descriptor, while the entry-point reference created by the example is released after it is installed.
