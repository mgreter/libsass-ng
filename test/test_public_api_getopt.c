#include "content_helpers.h"
#include "test.h"
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sass.h>

static char values[16][128];
static int value_count, flag_count, positional_count;

static void record_value(struct SassGetOpt* parser, union SassOptionValue value)
{
  (void)parser;
  assert(value.string != NULL && value_count < 16 && strlen(value.string) < 128);
  strcpy(values[value_count++], value.string);
}

static void record_flag(struct SassGetOpt* parser, union SassOptionValue value)
{
  (void)parser;
  assert(value.boolean);
  ++flag_count;
}

static void record_position(struct SassGetOpt* parser, const char* value)
{
  (void)parser;
  assert(positional_count == 0 && strcmp(value, "input.scss") == 0);
  ++positional_count;
}

static struct SassCompiler* compiler_new(void)
{
  struct SassCompiler* compiler = sass_make_compiler();
  assert(compiler != NULL);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_logger_colors(compiler, false);
  sass_compiler_set_logger_unicode(compiler, false);
  value_count = flag_count = positional_count = 0;
  return compiler;
}

static struct SassGetOpt* parser_new(struct SassCompiler* compiler)
{
  struct SassGetOpt* parser = sass_make_getopt(compiler);
  assert(parser != NULL);
  sass_getopt_register_option(parser, 'v', "verbose", "Flag", true, NULL, false, NULL, NULL, record_flag);
  sass_getopt_register_option(parser, 'k', "key", "Required", false, "VALUE", false, NULL, NULL, record_value);
  sass_getopt_register_option(parser, 'o', "optional", "Optional", false, "VALUE", true, "default", NULL, record_value);
  sass_getopt_register_argument(parser, true, "INPUT", record_position);
  return parser;
}

static void attached_values_and_legacy_clusters(void)
{
  struct SassCompiler* compiler = compiler_new();
  struct SassGetOpt* parser = parser_new(compiler);
  const char* args[] = { "-k24", "-vkpath=part", "-k-12", "-k==value", "-k=", "-ohello", "-o=vv", "-ov", "-vo", "-vv", "-vk", "detached", "-o", "separate", "input.scss" };
  const char* expected[] = { "24", "path=part", "-12", "=value", "", "hello", "vv", "default", "default", "detached", "separate" };
  size_t i;
  for (i = 0; i < sizeof(args) / sizeof(args[0]); ++i) sass_getopt_parse(parser, args[i]);
  sass_delete_getopt(parser);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(flag_count == 6 && positional_count == 1);
  assert(value_count == (int)(sizeof(expected) / sizeof(expected[0])));
  for (i = 0; i < sizeof(expected) / sizeof(expected[0]); ++i) assert(strcmp(values[i], expected[i]) == 0);
  sass_delete_compiler(compiler);
}

static void optional_detached_default(void)
{
  struct SassCompiler* compiler = compiler_new();
  struct SassGetOpt* parser = parser_new(compiler);
  sass_getopt_parse(parser, "-o");
  sass_getopt_parse(parser, "-v");
  sass_getopt_parse(parser, "-o");
  sass_delete_getopt(parser);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(value_count == 2 && !strcmp(values[0], "default") && !strcmp(values[1], "default"));
  assert(flag_count == 1);
  sass_delete_compiler(compiler);
}

static void default_typed_options(void)
{
  struct SassCompiler* compiler = compiler_new();
  struct SassGetOpt* parser = sass_make_getopt(compiler);
  struct SassImport* input;
  assert(parser != NULL);
  sass_getopt_populate_options(parser);
  sass_getopt_parse(parser, "-p3");
  sass_getopt_parse(parser, "-tcompressed");
  sass_getopt_parse(parser, "-fscss");
  sass_delete_getopt(parser);
  assert(sass_compiler_get_status(compiler) == 0);
  input = test_content_import(".a { x: 1.23456px; }", "input.scss");
  assert(input != NULL);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(strstr(sass_compiler_get_output_string(compiler), ".a{x:1.235px}") != NULL);
  sass_delete_compiler(compiler);
}

static void errors_and_ambiguity(void)
{
  struct SassCompiler* compiler = compiler_new();
  struct SassGetOpt* parser = parser_new(compiler);
  const char* message;
  sass_getopt_parse(parser, "-zstuff");
  sass_getopt_parse(parser, "-kvalue");
  sass_delete_getopt(parser);
  message = sass_error_get_string(sass_compiler_get_error(compiler));
  assert(message && strstr(message, "unrecognized option '--z'"));
  assert(value_count == 0);
  sass_delete_compiler(compiler);

  compiler = compiler_new(); parser = parser_new(compiler);
  sass_getopt_parse(parser, "-k");
  sass_delete_getopt(parser);
  message = sass_error_get_string(sass_compiler_get_error(compiler));
  assert(message && strstr(message, "option '-k' requires an argument"));
  sass_delete_compiler(compiler);

  compiler = compiler_new(); parser = parser_new(compiler);
  sass_getopt_register_option(parser, 'k', "duplicate", "Duplicate", true, NULL, false, NULL, NULL, record_flag);
  sass_getopt_parse(parser, "-kvalue");
  sass_delete_getopt(parser);
  message = sass_error_get_string(sass_compiler_get_error(compiler));
  assert(message && strstr(message, "option '-k' is ambiguous1"));
  sass_delete_compiler(compiler);

  compiler = compiler_new(); parser = parser_new(compiler);
  sass_getopt_register_option(parser, 'v', "duplicate", "Duplicate", true, NULL, false, NULL, NULL, record_flag);
  sass_getopt_parse(parser, "-ovrest");
  sass_delete_getopt(parser);
  message = sass_error_get_string(sass_compiler_get_error(compiler));
  assert(message && strstr(message, "option '-v' is ambiguous1"));
  assert(value_count == 1 && !strcmp(values[0], "default"));
  sass_delete_compiler(compiler);

  compiler = compiler_new(); parser = sass_make_getopt(compiler);
  assert(parser != NULL);
  sass_getopt_populate_options(parser);
  sass_getopt_parse(parser, "-pbad");
  sass_delete_getopt(parser);
  message = sass_error_get_string(sass_compiler_get_error(compiler));
  assert(message && strstr(message, "not a valid integer"));
  sass_delete_compiler(compiler);

  compiler = compiler_new(); parser = sass_make_getopt(compiler);
  assert(parser != NULL);
  sass_getopt_populate_options(parser);
  sass_getopt_parse(parser, "-fnot-a-syntax");
  sass_delete_getopt(parser);
  message = sass_error_get_string(sass_compiler_get_error(compiler));
  assert(message && strstr(message, "enum 'not-a-syntax' is not valid for option '-f'"));
  sass_delete_compiler(compiler);
}

static void no_filesystem_stdin(void)
{
  struct SassCompiler* compiler = compiler_new();
  struct SassGetOpt* parser;
  assert(sass_compiler_set_no_filesystem(compiler) == SASS_VFS_OK);
  parser = sass_make_getopt(compiler);
  assert(parser != NULL);
  sass_getopt_populate_arguments(parser);
  sass_getopt_parse(parser, "--");
  sass_delete_getopt(parser);
  assert(sass_compiler_get_status(compiler) != 0);
  assert(strstr(sass_error_get_string(sass_compiler_get_error(compiler)), "stdin denied"));
  sass_delete_compiler(compiler);
}

int main(void)
{
  TEST_BEGIN();
  TEST_RUN(no_filesystem_stdin());
  TEST_RUN(attached_values_and_legacy_clusters());
  TEST_RUN(optional_detached_default());
  TEST_RUN(default_typed_options());
  TEST_RUN(errors_and_ambiguity());
  return TEST_END();
}
