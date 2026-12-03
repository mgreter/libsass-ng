#include "test.h"
#include <stdio.h>
#include <string.h>
#include <sass.h>

static struct SassCompiler* compiler_for(const char* source, const char* path)
{
  struct SassCompiler* c = sass_make_compiler();
  struct SassImport* input = sass_make_content_import(source, path);
  assert(c && input);
  sass_compiler_set_suppress_stderr(c, true);
  sass_compiler_set_logger_colors(c, false);
  sass_compiler_set_logger_unicode(c, false);
  sass_compiler_set_output_style(c, SASS_STYLE_EXPANDED);
  sass_compiler_set_entry_point(c, input);
  sass_delete_import(input);
  return c;
}

static void run_phases(struct SassCompiler* c)
{
  sass_compiler_parse(c);
  sass_compiler_compile(c);
  sass_compiler_render(c);
}

static void check_import_list(void)
{
  struct SassImportList* list = sass_make_import_list();
  struct SassImport* a = sass_make_content_import("a {x: 1}", "a.scss");
  struct SassImport* b = sass_make_content_import("b {x: 2}", "b.sass");
  assert(list && a && b);
  assert(sass_import_get_type(a) == SASS_IMPORT_AUTO);
  sass_import_set_syntax(a, SASS_IMPORT_CSS);
  assert(sass_import_get_type(a) == SASS_IMPORT_CSS);
  sass_import_set_syntax(a, SASS_IMPORT_SASS);
  assert(sass_import_get_type(a) == SASS_IMPORT_SASS);
  assert(strcmp(sass_import_get_imp_path(a), "a.scss") == 0);
  assert(strcmp(sass_import_get_abs_path(a), "a.scss") == 0);
  assert(sass_import_get_error_message(a) == NULL);
  sass_import_set_error_message(a, "import failure");
  assert(strcmp(sass_import_get_error_message(a), "import failure") == 0);
  sass_import_list_push(list, a);
  sass_import_list_emplace(list, b);
  assert(sass_import_list_size(list) == 2);
  a = sass_import_list_shift(list);
  assert(strcmp(sass_import_get_imp_path(a), "a.scss") == 0);
  sass_delete_import(a);
  assert(sass_import_list_size(list) == 1);
  sass_delete_import_list(list);
  list = sass_make_import_list();
  assert(sass_import_list_shift(list) == NULL);
  sass_delete_import_list(list);
  assert(sass_import_list_size(NULL) == 0);
  assert(sass_import_list_shift(NULL) == NULL);
  sass_delete_import_list(NULL);
}

static void check_value_operations(void)
{
  static const enum SassOperator numeric[] = { SUB, MUL, DIV, MOD };
  static const double expected[] = { 4, 12, 3, 0 };
  static const enum SassOperator comparisons[] = { EQ, NEQ, GT, GTE, LT, LTE };
  static const bool result[] = { false, true, true, true, false, false };
  struct SassValue* a = sass_make_number(6, "");
  struct SassValue* b = sass_make_number(2, "");
  struct SassValue* v;
  struct SassValue* flag = sass_make_boolean(false);
  struct SassValue* text = sass_make_string("old", false);
  struct SassValue* list = sass_make_list(SASS_COMMA, false);
  size_t i;
  assert(a && b && flag && text && list);
  for (i = 0; i < sizeof(numeric) / sizeof(numeric[0]); ++i) {
    v = sass_value_op(numeric[i], a, b);
    assert(v && sass_value_is_number(v) && sass_number_get_value(v) == expected[i]);
    sass_delete_value(v);
  }
  for (i = 0; i < sizeof(comparisons) / sizeof(comparisons[0]); ++i) {
    v = sass_value_op(comparisons[i], a, b);
    assert(v && sass_value_is_boolean(v) && sass_boolean_get_value(v) == result[i]);
    sass_delete_value(v);
  }
  v = sass_value_op(OR, flag, a);
  assert(v && sass_value_is_number(v) && sass_number_get_value(v) == 6);
  sass_delete_value(v);
  v = sass_value_op(AND, flag, a);
  assert(v && sass_value_is_boolean(v) && !sass_boolean_get_value(v));
  sass_delete_value(v);
  sass_boolean_set_value(flag, true);
  v = sass_value_op(AND, flag, a);
  assert(v && sass_number_get_value(v) == 6);
  sass_delete_value(v);
  v = sass_value_op(OR, flag, a);
  assert(v && sass_boolean_get_value(v));
  sass_delete_value(v);
  sass_string_set_value(text, "new");
  sass_string_set_quoted(text, true);
  assert(strcmp(sass_string_get_value(text), "new") == 0 && sass_string_is_quoted(text));
  sass_list_set_value(list, 0, text);
  assert(sass_list_get_size(list) == 0);
  sass_delete_value(list);
  sass_delete_value(text);
  sass_delete_value(flag);
  sass_delete_value(a);
  sass_delete_value(b);
  a = sass_make_number(1000, "ms");
  sass_number_normalize(a);
  assert(sass_number_get_value(a) == 1 && strcmp(sass_number_get_unit(a), "s") == 0);
  sass_number_reduce(a);
  assert(sass_number_get_value(a) == 1 && strcmp(sass_number_get_unit(a), "s") == 0);
  sass_delete_value(a);
}

struct EnvState { int calls; };
static struct SassValue* change_environment(struct SassValue* args, struct SassCompiler* c, void* cookie)
{
  struct EnvState* state = (struct EnvState*)cookie;
  struct SassValue* global = sass_env_get_global(c, "global");
  struct SassValue* local = sass_env_get_lexical(c, "local");
  struct SassValue* replacement = sass_make_number(9, "");
  (void)args;
  assert(global && local && replacement);
  assert(sass_number_get_value(global) == 1);
  assert(sass_number_get_value(local) == 2);
  assert(sass_env_get_global(c, "local") == NULL);
  assert(sass_env_get_lexical(c, "missing") == NULL);
  assert(!sass_env_set_global(c, "missing", replacement));
  assert(!sass_env_set_lexical(c, "missing", replacement));
  assert(sass_env_set_global(c, "global", replacement));
  assert(sass_env_set_lexical(c, "local", replacement));
  assert(sass_number_get_value(sass_env_get_global(c, "global")) == 9);
  assert(sass_number_get_value(sass_env_get_lexical(c, "local")) == 9);
  sass_delete_value(replacement);
  ++state->calls;
  return sass_make_null();
}

static void check_environment(void)
{
  struct EnvState state = { 0 };
  struct SassCompiler* c = compiler_for(
    "$global: 1; @function run() { $local: 2; $ignore: change(); @return $local; }"
    ".result { local: run(); global: $global; }", "env.scss");
  struct SassFunction* fn = sass_make_function("change()", change_environment, &state);
  assert(fn);
  assert(sass_env_get_global(c, NULL) == NULL);
  assert(sass_env_get_lexical(c, NULL) == NULL);
  assert(!sass_env_set_global(c, NULL, NULL));
  assert(!sass_env_set_lexical(c, NULL, NULL));
  sass_compiler_add_custom_function(c, fn);
  run_phases(c);
  assert(sass_compiler_get_status(c) == 0 && state.calls == 1);
  assert(strstr(sass_compiler_get_output_string(c), "local: 9;") != NULL);
  assert(strstr(sass_compiler_get_output_string(c), "global: 9;") != NULL);
  sass_delete_compiler(c);
}

static void check_maps(void)
{
  static const enum SassSrcMapMode modes[] = { SASS_SRCMAP_NONE, SASS_SRCMAP_CREATE,
    SASS_SRCMAP_EMBED_LINK, SASS_SRCMAP_EMBED_JSON };
  size_t i;
  for (i = 0; i < sizeof(modes) / sizeof(modes[0]); ++i) {
    struct SassCompiler* c = compiler_for(".x { color: red; }", "map.scss");
    const char* footer;
    sass_compiler_set_output_path(c, "result.css");
    sass_compiler_set_srcmap_mode(c, modes[i]);
    sass_compiler_set_srcmap_embed_contents(c, true);
    run_phases(c);
    assert(sass_compiler_get_status(c) == 0);
    assert(strstr(sass_compiler_get_output_string(c), "color: red;") != NULL);
    footer = sass_compiler_get_footer_string(c);
    assert(sass_compiler_has_srcmap_file(c) ==
      (modes[i] == SASS_SRCMAP_CREATE || modes[i] == SASS_SRCMAP_EMBED_LINK));
    if (modes[i] == SASS_SRCMAP_NONE) {
      assert(footer == NULL && sass_compiler_get_srcmap_string(c) == NULL);
    } else {
      assert(strstr(sass_compiler_get_srcmap_string(c), "sourcesContent") != NULL);
      assert(strcmp(sass_compiler_get_srcmap_path(c), "result.css.map") == 0);
      if (modes[i] == SASS_SRCMAP_CREATE) assert(footer == NULL);
      if (modes[i] == SASS_SRCMAP_EMBED_LINK) assert(footer && strstr(footer, "result.css.map"));
      if (modes[i] == SASS_SRCMAP_EMBED_JSON) assert(footer && strstr(footer, "data:application/json;base64,"));
    }
    sass_delete_compiler(c);
  }
  {
    struct SassCompiler* c = compiler_for("a {x: 1}", NULL);
    sass_compiler_set_srcmap_mode(c, SASS_SRCMAP_EMBED_LINK);
    run_phases(c);
    assert(sass_compiler_get_status(c) == 0);
    assert(strstr(sass_compiler_get_footer_string(c), "data:application/json;base64,") != NULL);
    sass_delete_compiler(c);
  }
}

static void check_output_files(void)
{
  const char* css = "api-lifecycle-owned-output.css";
  const char* map = "api-lifecycle-owned-output.css.map";
  FILE* f;
  char buffer[8192];
  size_t n;
  struct SassCompiler* c = compiler_for(".write { answer: 42; }", "write.scss");
  f = fopen(css, "rb"); assert(f == NULL);
  f = fopen(map, "rb"); assert(f == NULL);
  sass_compiler_set_output_path(c, css);
  sass_compiler_set_srcmap_mode(c, SASS_SRCMAP_EMBED_LINK);
  assert(sass_compiler_execute(c) == 0);
  assert(sass_compiler_get_status(c) == 0);
  f = fopen(css, "rb"); assert(f); n = fread(buffer, 1, sizeof(buffer)-1, f); buffer[n] = 0; fclose(f);
  assert(strstr(buffer, "answer: 42;") && strstr(buffer, "sourceMappingURL=api-lifecycle-owned-output.css.map"));
  f = fopen(map, "rb"); assert(f); n = fread(buffer, 1, sizeof(buffer)-1, f); buffer[n] = 0; fclose(f);
  assert(strstr(buffer, "\"sources\"") && strstr(buffer, "write.scss"));
  sass_delete_compiler(c);
  assert(remove(css) == 0 && remove(map) == 0);
}

static void write_owned(const char* path, const char* text)
{
  FILE* f = fopen(path, "rb");
  assert(f == NULL);
  f = fopen(path, "wb");
  assert(f != NULL);
  assert(fwrite(text, 1, strlen(text), f) == strlen(text));
  assert(fclose(f) == 0);
}

struct LoaderState { int calls; const char* target; };
static struct SassImportList* path_loader(const char* url, struct SassImporter* importer,
  struct SassCompiler* compiler)
{
  struct LoaderState* state = (struct LoaderState*)sass_importer_get_cookie(importer);
  struct SassImportList* list = sass_make_import_list();
  struct SassImport* entry;
  const struct SassImport* current = sass_compiler_get_last_import(compiler);
  assert(strcmp(url, "virtual-path") == 0 && current != NULL);
  assert(strcmp(sass_import_get_imp_path(current), "loader.scss") == 0);
  ++state->calls;
  entry = sass_make_import(state->target, NULL, NULL, NULL, SASS_IMPORT_AUTO);
  assert(entry && list);
  sass_import_list_push(list, entry);
  return list;
}

static struct SassImportList* header_loader(const char* url, struct SassImporter* importer,
  struct SassCompiler* compiler)
{
  struct LoaderState* state = (struct LoaderState*)sass_importer_get_cookie(importer);
  struct SassImportList* list = sass_make_import_list();
  struct SassImport* first;
  struct SassImport* second;
  (void)compiler;
  assert(strcmp(url, "sass://header") == 0);
  ++state->calls;
  first = sass_make_import(NULL, NULL, sass_copy_c_string("$header-color: red;"), NULL, SASS_IMPORT_AUTO);
  second = sass_make_import(NULL, NULL, sass_copy_c_string("$header-size: 4px;"), NULL, SASS_IMPORT_AUTO);
  assert(list && first && second);
  sass_import_list_emplace(list, first);
  sass_import_list_push(list, second);
  return list;
}

static void check_loaders_and_files(void)
{
  const char* fixture = "_api-lifecycle-import.scss";
  struct LoaderState state = { 0, "api-lifecycle-import" };
  struct SassCompiler* c;
  struct SassImporter* loader;
  char* found;
  write_owned(fixture, ".loaded { color: blue; }");
  c = compiler_for("@import 'virtual-path';", "loader.scss");
  sass_compiler_set_work_directory(c, ".");
  sass_compiler_add_include_paths(c, ".");
  assert(sass_compiler_get_last_import(c) == NULL);
  found = sass_compiler_find_file(fixture, c);
  assert(found && strstr(found, fixture)); sass_free_c_string(found);
  found = sass_compiler_find_include("api-lifecycle-import", c);
  assert(found && strstr(found, fixture)); sass_free_c_string(found);
  assert(sass_compiler_find_include("api-lifecycle-absent", c) == NULL);
  assert(sass_compiler_find_file("api-lifecycle-absent", c) == NULL);
  loader = sass_make_importer(path_loader, 0, &state);
  assert(loader); sass_compiler_add_custom_importer(c, loader);
  run_phases(c);
  assert(sass_compiler_get_status(c) == 0 && state.calls == 1);
  assert(strstr(sass_compiler_get_output_string(c), "color: blue;") != NULL);
  sass_delete_compiler(c);
  assert(remove(fixture) == 0);

  state.calls = 0;
  c = compiler_for(".header { color: $header-color; size: $header-size; }", "header.scss");
  loader = sass_make_importer(header_loader, 0, &state);
  assert(loader); sass_compiler_add_custom_header(c, loader);
  run_phases(c);
  assert(sass_compiler_get_status(c) == 0 && state.calls == 1);
  assert(strstr(sass_compiler_get_output_string(c), "color: red;") != NULL);
  assert(strstr(sass_compiler_get_output_string(c), "size: 4px;") != NULL);
  sass_delete_compiler(c);

  state.calls = 0; state.target = "api-lifecycle-absent";
  c = compiler_for("@import 'virtual-path';", "loader.scss");
  loader = sass_make_importer(path_loader, 0, &state);
  assert(loader); sass_compiler_add_custom_importer(c, loader);
  sass_compiler_parse(c);
  assert(sass_compiler_get_status(c) != 0 && state.calls == 1);
  assert(strcmp(sass_error_get_string(sass_compiler_get_error(c)), "Can't find stylesheet \"api-lifecycle-absent\".\nAs requested by custom importer.") == 0);
  sass_delete_compiler(c);
}

static void check_phase_errors_and_syntax(void)
{
  struct SassCompiler* c = sass_make_compiler();
  assert(c); sass_compiler_set_suppress_stderr(c, true);
  assert(sass_compiler_get_entry_point(c) == NULL);
  sass_compiler_render(c);
  assert(sass_compiler_get_output_string(c) == NULL);
  sass_compiler_parse(c);
  assert(sass_compiler_get_status(c) != 0);
  assert(strcmp(sass_error_get_string(sass_compiler_get_error(c)), "No entry-point to compile given") == 0);
  sass_delete_compiler(c);

  c = compiler_for(".indented\n  color: green\n", "input.sass");
  sass_compiler_set_input_syntax(c, SASS_IMPORT_SASS);
  sass_compiler_set_output_style(c, SASS_STYLE_COMPRESSED);
  run_phases(c);
  assert(sass_compiler_get_status(c) == 0);
  assert(strcmp(sass_compiler_get_output_string(c), ".indented{color:green}\n") == 0);
  sass_delete_compiler(c);

  c = compiler_for(".css { color: blue; }", "input.css");
  run_phases(c);
  assert(sass_compiler_get_status(c) == 0);
  assert(strstr(sass_compiler_get_output_string(c), "color: blue;") != NULL);
  sass_delete_compiler(c);

  { FILE* f = fopen("api-lifecycle-owned-error.css", "rb"); assert(f == NULL); }
  c = compiler_for(".x { value: $missing; }", "errors.scss");
  sass_compiler_set_output_path(c, "api-lifecycle-owned-error.css");
  run_phases(c);
  assert(sass_compiler_get_status(c) != 0);
  sass_compiler_write_output(c);
  {
    char buffer[8192]; size_t n; FILE* f = fopen("api-lifecycle-owned-error.css", "rb");
    assert(f); n = fread(buffer, 1, sizeof(buffer)-1, f); buffer[n] = 0; fclose(f);
    assert(strstr(buffer, "Undefined variable") && strstr(buffer, "body::before"));
  }
  sass_delete_compiler(c);
  assert(remove("api-lifecycle-owned-error.css") == 0);
}

static void check_getopt_source_map(void)
{
  struct SassCompiler* c = compiler_for(".opt { value: 1.2345; }", "options.scss");
  struct SassGetOpt* parser = sass_make_getopt(c);
  assert(parser);
  sass_getopt_populate_options(parser);
  sass_getopt_parse(parser, "--include-path=.");
  sass_getopt_parse(parser, "--sourcemap=link");
  sass_getopt_parse(parser, "--sourcemap-file-urls");
  sass_getopt_parse(parser, "--sourcemap-contents");
  sass_getopt_parse(parser, "--sourcemap-path=custom.css.map");
  sass_getopt_parse(parser, "-lC");
  sass_delete_getopt(parser);
  assert(sass_compiler_get_status(c) == 0);
  sass_compiler_set_output_path(c, "custom.css");
  run_phases(c);
  assert(sass_compiler_get_status(c) == 0);
  assert(strstr(sass_compiler_get_srcmap_string(c), "file://") != NULL);
  assert(strstr(sass_compiler_get_srcmap_string(c), "sourcesContent") != NULL);
  assert(strstr(sass_compiler_get_footer_string(c), "custom.css.map") != NULL);
  assert(strstr(sass_compiler_get_output_string(c), "line 1") != NULL);
  sass_delete_compiler(c);
}
static struct SassValue* special_error(struct SassValue* args, struct SassCompiler* c, void* cookie)
{
  (void)args; (void)c; (void)cookie;
  return sass_make_error("bad */ quote \" slash \\ and \x1b[31mred\x1b[0m\nsecond");
}

static void check_error_rendering_and_io(void)
{
  struct SassCompiler* c = compiler_for(".x { value: special-error(); }", "message.scss");
  struct SassFunction* fn = sass_make_function("special-error()", special_error, NULL);
  char* css;
  assert(fn); sass_compiler_add_custom_function(c, fn);
  run_phases(c);
  assert(sass_compiler_get_status(c) != 0);
  css = sass_error_get_css(sass_compiler_get_error(c));
  assert(css && strstr(css, "body::before") && strstr(css, "bad *\xE2\x88\x95"));
  assert(strstr(css, "\\\"") && strstr(css, "\\\\") && strstr(css, "\\a "));
  assert(strchr(css, '\x1b') == NULL);
  sass_free_c_string(css);
  sass_delete_compiler(c);

  c = compiler_for(".x { color: red; }", "io.scss");
  sass_compiler_set_output_path(c, "api-lifecycle-nonexistent-directory/output.css");
  run_phases(c);
  assert(sass_compiler_get_status(c) == 0);
  sass_compiler_write_output(c);
  assert(sass_compiler_get_status(c) != 0);
  assert(strstr(sass_error_get_string(sass_compiler_get_error(c)), "Error opening output file") != NULL);
  sass_delete_compiler(c);

  c = compiler_for(".x { color: red; }", "io.scss");
  sass_compiler_set_output_path(c, "io.css");
  sass_compiler_set_srcmap_path(c, "api-lifecycle-nonexistent-directory/output.map");
  sass_compiler_set_srcmap_mode(c, SASS_SRCMAP_CREATE);
  run_phases(c);
  assert(sass_compiler_get_status(c) == 0);
  sass_compiler_write_srcmap(c);
  assert(sass_compiler_get_status(c) != 0);
  assert(strcmp(sass_error_get_string(sass_compiler_get_error(c)), "Error opening srcmap file") == 0);
  sass_delete_compiler(c);
}

static void check_ambiguous_loader(void)
{
  struct LoaderState state = { 0, "api-lifecycle-ambig" };
  struct SassCompiler* c;
  struct SassImporter* loader;
  write_owned("_api-lifecycle-ambig.scss", ".a {x: 1}");
  write_owned("api-lifecycle-ambig.scss", ".b {x: 2}");
  c = compiler_for("@import 'virtual-path';", "loader.scss");
  loader = sass_make_importer(path_loader, 0, &state);
  assert(loader); sass_compiler_add_custom_importer(c, loader);
  sass_compiler_parse(c);
  assert(sass_compiler_get_status(c) != 0 && state.calls == 1);
  assert(strcmp(sass_error_get_string(sass_compiler_get_error(c)),
    "CustomImportAmbigous \"api-lifecycle-ambig\".\nAs requested by custom importer.") == 0);
  sass_delete_compiler(c);
  assert(remove("_api-lifecycle-ambig.scss") == 0);
  assert(remove("api-lifecycle-ambig.scss") == 0);
}

static void check_short_option_errors(void)
{
  const char* values[] = { "bogus", "comp", NULL };
  const char* messages[] = { "enum 'bogus' is not valid for option '-t'",
    "enum 'comp' for option '-t' is ambiguous", "option '-t' requires an argument" };
  size_t i;
  for (i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
    struct SassCompiler* c = sass_make_compiler();
    struct SassGetOpt* parser;
    assert(c); sass_compiler_set_suppress_stderr(c, true);
    sass_compiler_set_logger_colors(c, false);
    parser = sass_make_getopt(c); assert(parser);
    sass_getopt_populate_options(parser);
    sass_getopt_parse(parser, "-t");
    if (values[i]) sass_getopt_parse(parser, values[i]);
    sass_delete_getopt(parser);
    assert(sass_compiler_get_status(c) != 0);
    assert(strstr(sass_error_get_string(sass_compiler_get_error(c)), messages[i]) != NULL);
    assert(sass_error_get_line(sass_compiler_get_error(c)) == 0);
    assert(sass_error_get_path(sass_compiler_get_error(c)) == NULL);
    sass_delete_compiler(c);
  }
}
static void check_entry_replacement_and_rerender(void)
{
  struct SassCompiler* c = compiler_for(".old { value: 1; }", "old.scss");
  struct SassImport* replacement = sass_make_content_import(".new { value: 2; }", "new.scss");
  assert(replacement);
  sass_compiler_set_entry_point(c, replacement);
  sass_delete_import(replacement);
  assert(strcmp(sass_import_get_imp_path(sass_compiler_get_entry_point(c)), "new.scss") == 0);
  sass_compiler_set_srcmap_mode(c, SASS_SRCMAP_EMBED_JSON);
  sass_compiler_parse(c);
  sass_compiler_parse(c);
  sass_compiler_compile(c);
  sass_compiler_compile(c);
  sass_compiler_render(c);
  assert(sass_compiler_get_status(c) == 0);
  assert(strstr(sass_compiler_get_output_string(c), ".new") != NULL);
  assert(strstr(sass_compiler_get_output_string(c), ".old") == NULL);
  assert(strstr(sass_compiler_get_footer_string(c), "data:application/json;base64,") != NULL);
  sass_compiler_set_srcmap_mode(c, SASS_SRCMAP_NONE);
  sass_compiler_render(c);
  assert(sass_compiler_get_status(c) == 0);
  assert(strstr(sass_compiler_get_output_string(c), "value: 2;") != NULL);
  assert(sass_compiler_get_srcmap_string(c) == NULL);
  assert(sass_compiler_get_footer_string(c) == NULL);
  sass_delete_compiler(c);
}
int main(void)
{
  TEST_BEGIN();
  TEST_RUN(check_import_list());
  TEST_RUN(check_value_operations());
  TEST_RUN(check_environment());
  TEST_RUN(check_maps());
  TEST_RUN(check_output_files());
  TEST_RUN(check_loaders_and_files());
  TEST_RUN(check_phase_errors_and_syntax());
  TEST_RUN(check_getopt_source_map());
  TEST_RUN(check_ambiguous_loader());
  TEST_RUN(check_error_rendering_and_io());
  TEST_RUN(check_short_option_errors());
  TEST_RUN(check_entry_replacement_and_rerender());
  return TEST_END();
}
