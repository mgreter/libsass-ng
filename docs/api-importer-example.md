# Custom importer example

This example handles the URL `virtual` with in-memory SCSS and declines other URLs. The content path supplies a stable source identity for diagnostics and relative resolution. A cookie records allocation failures for the recognized URL so the host can reject the compilation instead of accepting fallback output.

```c
#include <stdio.h>
#include <string.h>
#include <sass/compiler.h>
#include <sass/importer.h>
#include <sass/import.h>
#include <sass/error.h>

struct ImporterState {
  int allocation_failed;
};

static struct SassImportList* import_virtual(const char* url,
  struct SassImporter* importer, struct SassCompiler* compiler)
{
  (void)compiler;
  if (strcmp(url, "virtual") != 0)
    return NULL; /* try the next importer, then normal resolution */

  struct ImporterState* state =
    (struct ImporterState*)sass_importer_get_cookie(importer);
  struct SassImportList* list = sass_make_import_list();
  if (!list) {
    state->allocation_failed = 1;
    return NULL; /* no list can be returned; fallback may run */
  }

  const char source[] = "from-memory { color: green; }";
  struct SassImport* entry = NULL;
  if (sass_make_content_import_copy(source, sizeof(source) - 1,
      "memory/_virtual.scss", &entry) != SASS_CONTENT_OK) {
    state->allocation_failed = 1;
    return list; /* claim the URL with an empty list; do not trigger fallback */
  }

  sass_import_list_push(list, entry); /* list now owns entry */
  return list;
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

  struct ImporterState state = { 0 };
  struct SassImporter* importer = sass_make_importer(import_virtual, 0, &state);
  if (!importer) {
    fputs("Could not create custom importer\n", stderr);
    sass_delete_compiler(compiler);
    return 1;
  }
  sass_compiler_add_custom_importer(compiler, importer);

  const char source[] = "@import 'virtual';";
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
  if (state.allocation_failed) {
    fputs("Host error: importer allocation failed for URL 'virtual'\n", stderr);
    if (status == 0) status = 1;
  }
  if (status == 0)
    fputs(sass_compiler_get_output_string(compiler), stdout);

  sass_delete_compiler(compiler); /* also releases the registered importer */
  return status;
}
```

The importer returns a non-NULL list for `virtual` during normal operation, so no later importer or filesystem fallback is consulted for that request. Return NULL when the importer does not recognize a URL. If constructing the list itself fails, no non-NULL result can be returned: this example flags the failure and returns NULL, so LibSass may try another importer or filesystem resolution. The host checks the cookie flag after the compiler phases and rejects output even if fallback happened to succeed. If the list exists but creating the content entry fails, returning that empty list claims the URL and prevents fallback; the host still rejects the result based on the flag. In production, an allocated import carrying an explicit error message is preferable when available.
