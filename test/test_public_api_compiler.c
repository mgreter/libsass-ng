#include "content_helpers.h"
#include "test.h"
#include <string.h>
#include <sass.h>

enum ImportBehavior { IMPORT_SOURCE, IMPORT_ERROR };
struct ImportState { enum ImportBehavior behavior; int calls; };

static struct SassImportList* import_from_memory(
  const char* url, struct SassImporter* importer, struct SassCompiler* compiler)
{
  struct ImportState* state = (struct ImportState*)sass_importer_get_cookie(importer);
  struct SassImportList* imports = sass_make_import_list();
  struct SassImport* imported;
  (void)compiler;

  assert(state != NULL);
  assert(strcmp(url, "token") == 0);
  ++state->calls;
  imported = test_owned_import(url, "virtual/_token.scss",
    state->behavior == IMPORT_SOURCE ? sass_copy_c_string("$token: red;") : NULL,
    NULL, SASS_IMPORT_SCSS);
  assert(imported != NULL);
  if (state->behavior == IMPORT_ERROR)
    test_import_error(imported, "controlled importer rejection");
  sass_import_list_push(imports, imported);
  return imports;
}

static struct SassCompiler* make_compiler(const char* source, const char* path)
{
  struct SassCompiler* compiler = sass_make_compiler();
  struct SassImport* input = test_content_import(source, path);
  assert(compiler != NULL && input != NULL);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_logger_colors(compiler, false);
  sass_compiler_set_logger_unicode(compiler, false);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  return compiler;
}

static void check_options_and_importer(void)
{
  struct ImportState state = { IMPORT_SOURCE, 0 };
  struct SassCompiler* compiler = make_compiler(
    "@import \"token\"; .a { value: 1.23456789px; color: $token; }", "entry.scss");
  struct SassImporter* importer = sass_make_importer(import_from_memory, 3.5, &state);
  const char* output;
  const char* srcmap;

  assert(importer != NULL);
  assert(sass_importer_get_lambda(importer) == import_from_memory);
  assert(sass_importer_get_priority(importer) == 3.5);
  assert(sass_importer_get_cookie(importer) == &state);
  sass_compiler_add_custom_importer(compiler, importer);
  assert(sass_compiler_get_precision(compiler) == 10);
  sass_compiler_set_precision(compiler, -1);
  assert(sass_compiler_get_precision(compiler) == 0);
  sass_compiler_set_precision(compiler, 101);
  assert(sass_compiler_get_precision(compiler) == 100);
  sass_compiler_set_precision(compiler, 3);
  sass_compiler_set_input_syntax(compiler, SASS_IMPORT_SCSS);
  sass_compiler_set_output_path(compiler, "api-output.css");
  assert(strcmp(sass_compiler_get_output_path(compiler), "api-output.css") == 0);
  assert(sass_compiler_has_output_file(compiler));
  sass_compiler_set_srcmap_mode(compiler, SASS_SRCMAP_CREATE);
  sass_compiler_set_srcmap_path(compiler, "api-output.css.map");
  assert(strcmp(sass_compiler_get_srcmap_path(compiler), "api-output.css.map") == 0);
  sass_compiler_set_srcmap_root(compiler, "/public-api");
  sass_compiler_set_srcmap_embed_contents(compiler, true);
  sass_compiler_set_srcmap_file_urls(compiler, false);
  sass_compiler_set_srcmap_details(compiler, true, true);

  sass_compiler_parse(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  sass_compiler_compile(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(state.calls == 1);
  output = sass_compiler_get_output_string(compiler);
  assert(output != NULL);
  assert(strstr(output, "value: 1.235px;") != NULL);
  assert(strstr(output, "color: red;") != NULL);
  assert(sass_compiler_get_warn_string(compiler) == NULL);
  assert(sass_compiler_get_included_files_count(compiler) >= 2);
  assert(sass_compiler_get_included_file_path(compiler, 0) != NULL);
  assert(sass_compiler_get_included_file_path(compiler, 999) == NULL);
  srcmap = sass_compiler_get_srcmap_string(compiler);
  assert(srcmap != NULL && strstr(srcmap, "sources") != NULL);
  assert(sass_compiler_get_footer_string(compiler) == NULL);
  sass_delete_compiler(compiler);
}

static void check_importer_failure(void)
{
  struct ImportState state = { IMPORT_ERROR, 0 };
  struct SassCompiler* compiler = make_compiler("@import \"token\";", "failure.scss");
  struct SassImporter* importer = sass_make_importer(import_from_memory, 0, &state);
  const struct SassError* error;
  const char* message;

  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_add_custom_importer(compiler, importer);
  sass_compiler_parse(compiler);
  assert(sass_compiler_get_status(compiler) != 0);
  assert(state.calls == 1);
  error = sass_compiler_get_error(compiler);
  assert(error != NULL);
  message = sass_error_get_string(error);
  assert(message != NULL && strstr(message, "controlled importer rejection") != NULL);
  sass_delete_compiler(compiler);
}

static void check_compiler_error_details(void)
{
  struct SassCompiler* compiler = make_compiler(".bad {\n  value: $missing;\n}", "error.scss");
  const struct SassError* error;
  char* css;
  char* json;
  const struct SassTrace* trace;
  size_t trace_count;

  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) != 0);
  error = sass_compiler_get_error(compiler);
  assert(error != NULL);
  assert(sass_error_get_status(error) == sass_compiler_get_status(compiler));
  assert(strstr(sass_error_get_string(error), "Undefined variable") != NULL);
  assert(strcmp(sass_error_get_path(error), "error.scss") == 0);
  assert(sass_error_get_line(error) == 2);
  assert(sass_error_get_column(error) > 0);
  assert(strstr(sass_error_get_content(error), "$missing") != NULL);
  assert(strstr(sass_error_get_formatted(error), "Undefined variable") != NULL);
  trace_count = sass_error_count_traces(error);
  assert(trace_count > 0);
  trace = sass_error_last_trace(error);
  assert(trace != NULL);
  assert(sass_error_get_trace(error, 0) != NULL);
  assert(sass_error_get_trace(error, trace_count) == NULL);
  css = sass_error_get_css(error);
  json = sass_error_get_json(error);
  assert(css != NULL && strstr(css, "Undefined variable") != NULL);
  assert(json != NULL && strstr(json, "Undefined variable") != NULL);
  sass_free_c_string(css);
  sass_free_c_string(json);
  sass_delete_compiler(compiler);
}

static void check_interpolated_at_rules(void)
{
  const struct {
    const char* source;
    const char* output;
    const char* warning;
  } cases[] = {
    {
      "@supports (#{\"selector(:has(*))\"} or (display: grid) or (display: flex)) "
      "{ .yes { display: grid; } }",
      "@supports selector(:has(*)) or (display: grid) or (display: flex) {\n"
      "  .yes {\n    display: grid;\n  }\n}\n",
      NULL
    },
    {
      "$url: \"https://example.test/\";\n"
      "@-moz-document #{$url} { .moz { color: red; } }",
      "@-moz-document https://example.test/ {\n"
      "  .moz {\n    color: red;\n  }\n}\n",
      "@-moz-document is deprecated"
    }
  };
  size_t i;
  for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
    struct SassCompiler* compiler = make_compiler(cases[i].source, "input.scss");
    const char* output;
    const char* warning;
    sass_compiler_parse(compiler);
    sass_compiler_compile(compiler);
    sass_compiler_render(compiler);
    assert(sass_compiler_get_status(compiler) == 0);
    output = sass_compiler_get_output_string(compiler);
    assert(output != NULL && strcmp(output, cases[i].output) == 0);
    warning = sass_compiler_get_warn_string(compiler);
    if (cases[i].warning != NULL)
      assert(warning != NULL && strstr(warning, cases[i].warning) != NULL);
    else
      assert(warning == NULL);
    sass_delete_compiler(compiler);
  }
}

static void check_argument_and_private_member_errors(void)
{
  const struct {
    const char* source;
    const char* message;
  } cases[] = {
    {
      "@use \"theme\";\ntheme.$_secret: red;",
      "Private members can't be accessed from outside their modules."
    },
    {
      "@function required($a, $b: 1) { @return $a + $b; }\n"
      ".result { value: required(1, $a: 2); }",
      "Argument $a was passed both by position and by name."
    }
  };
  size_t i;
  for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
    struct SassCompiler* compiler = make_compiler(cases[i].source, "input.scss");
    const struct SassError* error;
    sass_compiler_parse(compiler);
    sass_compiler_compile(compiler);
    sass_compiler_render(compiler);
    assert(sass_compiler_get_status(compiler) != 0);
    error = sass_compiler_get_error(compiler);
    assert(error != NULL);
    assert(strcmp(sass_error_get_string(error), cases[i].message) == 0);
    assert(strcmp(sass_error_get_path(error), "input.scss") == 0);
    assert(sass_error_get_line(error) == 2);
    sass_delete_compiler(compiler);
  }
}

int main(void)
{
  TEST_BEGIN();
  TEST_RUN(check_options_and_importer());
  TEST_RUN(check_importer_failure());
  TEST_RUN(check_compiler_error_details());
  TEST_RUN(check_interpolated_at_rules());
  TEST_RUN(check_argument_and_private_member_errors());
  return TEST_END();
}
