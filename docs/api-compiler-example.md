# Compiler examples

## Compile text in memory

Save this as `compile.c`. The virtual path gives diagnostics and relative
imports a name; use an appropriate path and configure include paths for your
application. This example writes CSS itself and prints warnings even if a later
phase fails.

```c
#include <sass.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
  const char source[] = "$gap: 6px; .box { margin: $gap * 2; }";
  struct SassCompiler *compiler = sass_make_compiler();
  struct SassImport *input = NULL;
  int status;
  if (!compiler) {
    fputs("Could not create compiler\n", stderr);
    return 1;
  }
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_logger_colors(compiler, false);
  sass_compiler_set_logger_unicode(compiler, false);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  if (sass_make_content_import_copy(source, strlen(source), "input.scss", &input)
      != SASS_CONTENT_OK) {
    fputs("Could not create input\n", stderr);
    sass_delete_compiler(compiler);
    return 1;
  }
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);

  sass_compiler_parse(compiler);
  if (!sass_compiler_get_status(compiler)) sass_compiler_compile(compiler);
  if (!sass_compiler_get_status(compiler)) sass_compiler_render(compiler);
  status = sass_compiler_get_status(compiler);
  {
    const char *warnings = sass_compiler_get_warn_string(compiler);
    if (warnings) fputs(warnings, stderr);
  }
  if (status) {
    const struct SassError *error = sass_compiler_get_error(compiler);
    const char *message = error ? sass_error_get_formatted(error) : NULL;
    fputs(message ? message : "Compilation failed\n", stderr);
  } else {
    const char *css = sass_compiler_get_output_string(compiler);
    const char *footer = sass_compiler_get_footer_string(compiler);
    if (css) fputs(css, stdout);
    if (footer) fputs(footer, stdout);
  }
  sass_delete_compiler(compiler);
  return status ? 1 : 0;
}
```

With a make-built library on a Unix-like system, compile and link the C object
using the C++ driver, which also links the C++ runtime:

```sh
cc -Iinclude -c compile.c -o compile.o
c++ compile.o -Llib -lsass -o compile
./compile
```

The generated CSS includes `.box { margin: 12px; }` in expanded form. If using
a shared library, configure the system's runtime library search path as needed.

## Compile a file

Replace the content-import creation in the example with the following and keep
the entry-point attachment and phase/error handling unchanged:

```c
input = sass_make_file_import("styles/main.scss");
if (!input) {
  fputs("Could not create file import\n", stderr);
  sass_delete_compiler(compiler);
  return 1;
}
sass_compiler_add_include_paths(compiler, "styles/vendor");
```

The file is read during compilation; a missing or invalid file is reported by
compiler status and diagnostics. See [imports](api-import.md) for syntax and
ownership details.
