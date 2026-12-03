#include "content_helpers.h"
#include "test.h"
#include <string.h>
#include <sass.h>

struct CallbackState { int calls; int saw_argument; };
struct ImportState { int calls; };

static struct SassValue* fail_function(struct SassValue* args,
  struct SassCompiler* compiler, void* cookie)
{
  struct CallbackState* state = (struct CallbackState*)cookie;
  struct SassValue* value = sass_list_at(args, 0);
  (void)compiler;
  assert(state != NULL);
  assert(sass_value_is_list(args) && sass_list_get_size(args) == 1);
  assert(sass_value_is_number(value));
  state->saw_argument = sass_number_get_value(value) == 8;
  ++state->calls;
  return test_error("intentional C callback failure");
}

static struct SassImportList* import_memory(const char* url,
  struct SassImporter* importer, struct SassCompiler* compiler)
{
  struct ImportState* state = (struct ImportState*)sass_importer_get_cookie(importer);
  struct SassImportList* imports = sass_make_import_list();
  struct SassImport* item;
  (void)compiler;
  assert(state != NULL);
  assert(strcmp(url, "virtual") == 0);
  ++state->calls;
  item = test_owned_import(url, "memory/_virtual.scss",
    sass_copy_c_string(".imported { answer: 42; }"), NULL, SASS_IMPORT_SCSS);
  assert(item != NULL);
  sass_import_list_push(imports, item);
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

static void check_callback_metadata_and_ownership(void)
{
  struct CallbackState state = { 0, 0 };
  struct SassFunction* function = sass_make_function("c_failure($value)",
    fail_function, &state);
  assert(function != NULL);
  assert(strcmp(sass_function_get_signature(function), "c_failure($value)") == 0);
  assert(sass_function_get_lambda(function) == fail_function);
  assert(sass_function_get_cookie(function) == &state);
  sass_delete_function(function);

  {
    struct ImportState import_state = { 0 };
    struct SassImporter* importer = sass_make_importer(import_memory, 4.25,
      &import_state);
    assert(importer != NULL);
    assert(sass_importer_get_lambda(importer) == import_memory);
    assert(sass_importer_get_priority(importer) == 4.25);
    assert(sass_importer_get_cookie(importer) == &import_state);
    sass_delete_importer(importer);
  }
}

static void check_importer_callback_lifecycle(void)
{
  struct ImportState state = { 0 };
  struct SassCompiler* compiler = make_compiler("@import \"virtual\";", "entry.scss");
  struct SassImporter* importer = sass_make_importer(import_memory, 4.25, &state);
  const char* output;
  assert(importer != NULL);
  sass_compiler_add_custom_importer(compiler, importer);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(state.calls == 1);
  output = sass_compiler_get_output_string(compiler);
  assert(output != NULL && strstr(output, "answer: 42;") != NULL);
  sass_delete_compiler(compiler);
}

static void check_function_error_trace_lifecycle(void)
{
  struct CallbackState state = { 0, 0 };
  struct SassCompiler* compiler = make_compiler(
    "@function wrap($x) { @return c_failure($x); }\n"
    ".error { value: wrap(8); }", "trace.scss");
  struct SassFunction* function = sass_make_function("c_failure($value)",
    fail_function, &state);
  const struct SassError* error;
  size_t count;
  size_t i;
  int saw_function_trace = 0;

  assert(function != NULL);
  assert(sass_function_get_cookie(function) == &state);
  sass_compiler_add_custom_function(compiler, function);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) != 0);
  assert(state.calls == 1 && state.saw_argument);
  error = sass_compiler_get_error(compiler);
  assert(error != NULL);
  assert(strstr(sass_error_get_string(error), "intentional C callback failure") != NULL);
  count = sass_error_count_traces(error);
  assert(count > 0);
  assert(sass_error_last_trace(error) != NULL);
  assert(sass_error_get_trace(error, count) == NULL);

  for (i = 0; i < count; ++i) {
    const struct SassTrace* trace = sass_error_get_trace(error, i);
    const struct SassSrcSpan* span;
    struct SassSource* source;
    const char* name;
    const char* content;
    assert(trace != NULL);
    name = sass_trace_get_name((struct SassTrace*)trace);
    assert(name != NULL);
    if (sass_trace_was_fncall((struct SassTrace*)trace))
      saw_function_trace = 1;
    span = sass_trace_get_srcspan((struct SassTrace*)trace);
    assert(span != NULL);
    (void)sass_srcspan_get_src_ln((struct SassSrcSpan*)span);
    (void)sass_srcspan_get_src_col((struct SassSrcSpan*)span);
    assert(sass_srcspan_get_src_line((struct SassSrcSpan*)span) > 0);
    assert(sass_srcspan_get_src_column((struct SassSrcSpan*)span) > 0);
    (void)sass_srcspan_get_span_ln((struct SassSrcSpan*)span);
    (void)sass_srcspan_get_span_col((struct SassSrcSpan*)span);
    source = sass_srcspan_get_source((struct SassSrcSpan*)span);
    assert(source != NULL);
    assert(sass_source_get_abs_path(source) != NULL);
    assert(strcmp(sass_source_get_imp_path(source), "trace.scss") == 0);
    content = sass_source_get_content(source);
    assert(content != NULL && strstr(content, "@function wrap") != NULL);
    (void)sass_source_get_srcmap(source);
  }
  assert(saw_function_trace);
  sass_delete_compiler(compiler);
}

int main(void)
{
  TEST_BEGIN();
  TEST_RUN(check_callback_metadata_and_ownership());
  TEST_RUN(check_importer_callback_lifecycle());
  TEST_RUN(check_function_error_trace_lifecycle());
  return TEST_END();
}
