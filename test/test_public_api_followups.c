#include "content_helpers.h"
#include "test.h"
#include <stdio.h>
#include <string.h>
#include <sass.h>

static struct SassCompiler* compiler_with(struct SassImport* input)
{
  struct SassCompiler* compiler = sass_make_compiler();
  assert(compiler && input);
  sass_compiler_set_logger_colors(compiler, false);
  sass_compiler_set_logger_unicode(compiler, false);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  return compiler;
}

static struct SassCompiler* content(const char* text, const char* path)
{
  return compiler_with(test_content_import(text, path));
}

static void parse_compile_render(struct SassCompiler* compiler)
{
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
}

static void check_syntax(const char* text, const char* path,
  enum SassImportSyntax option, enum SassImportSyntax explicit_syntax, int expected)
{
  struct SassImport* input = test_content_import(text, path);
  struct SassCompiler* compiler;
  assert(input);
  sass_import_set_syntax(input, explicit_syntax);
  compiler = compiler_with(input);
  sass_compiler_set_input_syntax(compiler, option);
  parse_compile_render(compiler);
  assert(sass_compiler_get_status(compiler) == expected);
  if (!expected)
    assert(strcmp(sass_compiler_get_output_string(compiler), ".x {\n  color: red;\n}\n") == 0);
  sass_delete_compiler(compiler);
}

static struct SassImportList* import_scss(const char* url,
  struct SassImporter* importer, struct SassCompiler* compiler)
{
  struct SassImportList* list = sass_make_import_list();
  struct SassImport* input;
  (void)importer; (void)compiler;
  assert(strcmp(url, "child") == 0 && list);
  input = test_owned_import(url, "child.scss", sass_copy_c_string(".x { color: red; }"), NULL, SASS_IMPORT_AUTO);
  assert(input);
  sass_import_list_push(list, input);
  return list;
}

static void test_syntax(void)
{
  struct SassCompiler* compiler;
  FILE* file;
  check_syntax(".x\n  color: red\n", "forced.scss", SASS_IMPORT_SASS, SASS_IMPORT_AUTO, 0);
  check_syntax(".x\n  color: red\n", "forced.sass", SASS_IMPORT_AUTO, SASS_IMPORT_AUTO, 0);
  check_syntax(".x { color: red; }", "forced.sass", SASS_IMPORT_SCSS, SASS_IMPORT_AUTO, 0);
  check_syntax(".x { color: red; }", "forced.sass", SASS_IMPORT_SASS, SASS_IMPORT_SCSS, 0);
  check_syntax(".x\n  color: red\n", "forced.scss", SASS_IMPORT_SCSS, SASS_IMPORT_SASS, 0);
  check_syntax(".x\n  color: red\n", "forced.scss", SASS_IMPORT_AUTO, SASS_IMPORT_AUTO, 1);
  check_syntax(".x { color: red; }", "forced.scss", SASS_IMPORT_CSS, SASS_IMPORT_AUTO, 0);
  compiler = content("@import 'child'\n", "entry.scss");
  sass_compiler_set_input_syntax(compiler, SASS_IMPORT_SASS);
  sass_compiler_add_custom_importer(compiler, sass_make_importer(import_scss, 0, NULL));
  parse_compile_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(strcmp(sass_compiler_get_output_string(compiler), ".x {\n  color: red;\n}\n") == 0);
  sass_delete_compiler(compiler);
  file = fopen("followup-syntax.scss", "wb");
  assert(file); assert(fputs(".x\n  color: red\n", file) >= 0); assert(fclose(file) == 0);
  compiler = compiler_with(sass_make_file_import("followup-syntax.scss"));
  sass_compiler_set_input_syntax(compiler, SASS_IMPORT_SASS);
  parse_compile_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(strcmp(sass_compiler_get_output_string(compiler), ".x {\n  color: red;\n}\n") == 0);
  sass_delete_compiler(compiler);
  assert(remove("followup-syntax.scss") == 0);
}

static void test_execute(void)
{
  struct SassCompiler* compiler = content(".x { color: red; }", "input.scss");
  int result;
  sass_compiler_set_output_path(compiler, ".");
  result = sass_compiler_execute(compiler);
  assert(result == 1 && sass_compiler_get_status(compiler) == result);
  assert(strstr(sass_error_get_string(sass_compiler_get_error(compiler)), "Error opening output file") != NULL);
  assert(strcmp(sass_compiler_get_output_string(compiler), ".x {\n  color: red;\n}\n") == 0);
  /* Failed compilers are terminal; changing the path does not clear the error. */
  sass_compiler_set_output_path(compiler, "followup-retry.css");
  assert(sass_compiler_execute(compiler) == 1);
  sass_delete_compiler(compiler);
  assert(remove("followup-retry.css") == 0);

  compiler = content(".x { color: red; }", "input.scss");
  sass_compiler_set_output_path(compiler, "followup-retry.css");
  sass_compiler_set_srcmap_mode(compiler, SASS_SRCMAP_CREATE);
  sass_compiler_set_srcmap_path(compiler, ".");
  result = sass_compiler_execute(compiler);
  assert(result == 3 && sass_compiler_get_status(compiler) == result);
  assert(strcmp(sass_error_get_string(sass_compiler_get_error(compiler)), "Error opening srcmap file") == 0);
  assert(sass_compiler_get_srcmap_string(compiler) != NULL);
  sass_delete_compiler(compiler);
  assert(remove("followup-retry.css") == 0);

  compiler = content(".x { color: $missing; }", "input.scss");
  sass_compiler_set_output_path(compiler, ".");
  result = sass_compiler_execute(compiler);
  assert(result == 1 && sass_compiler_get_status(compiler) == result);
  assert(strstr(sass_error_get_string(sass_compiler_get_error(compiler)), "Undefined variable") != NULL);
  assert(strstr(sass_error_get_formatted(sass_compiler_get_error(compiler)), "$missing") != NULL);
  sass_delete_compiler(compiler);

  compiler = content(".x { color: red; }", "input.scss");
  sass_compiler_set_output_path(compiler, "followup-retry.css");
  sass_compiler_set_srcmap_mode(compiler, SASS_SRCMAP_CREATE);
  sass_compiler_set_srcmap_path(compiler, "followup-retry.css.map");
  result = sass_compiler_execute(compiler);
  assert(result == 0 && sass_compiler_get_status(compiler) == 0);
  sass_delete_compiler(compiler);
  assert(remove("followup-retry.css") == 0);
  assert(remove("followup-retry.css.map") == 0);
}

int main(void)
{
  TEST_BEGIN();
  TEST_RUN(test_syntax());
  TEST_RUN(test_execute());
  return TEST_END();
}
