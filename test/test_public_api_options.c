// Needed for fileno() with strict -std=c99 on POSIX systems.
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include "content_helpers.h"
#include "test.h"
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sass.h>
#ifdef _WIN32
#include <io.h>
#define test_dup _dup
#define test_dup2 _dup2
#define test_close _close
#define test_fileno _fileno
#else
#include <unistd.h>
#define test_dup dup
#define test_dup2 dup2
#define test_close close
#define test_fileno fileno
#endif

struct OptionState { int booleans; bool boolean_values[2]; int strings; char values[4][64]; };
static struct OptionState* state;

static void copy_text(char* destination, size_t size, const char* source)
{
  size_t length;
  assert(source != NULL && size > 0);
  length = strlen(source);
  assert(length < size);
  memcpy(destination, source, length + 1);
}

static void record_boolean(struct SassGetOpt* parser, union SassOptionValue value)
{
  (void)parser;
  assert(state != NULL && state->booleans < 2);
  state->boolean_values[state->booleans++] = value.boolean;
}

static void record_string(struct SassGetOpt* parser, union SassOptionValue value)
{
  (void)parser;
  assert(state != NULL && state->strings < 4);
  copy_text(state->values[state->strings++], 64, value.string);
}

static struct SassCompiler* new_compiler(void)
{
  struct SassCompiler* compiler = sass_make_compiler();
  assert(compiler != NULL);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_logger_colors(compiler, false);
  sass_compiler_set_logger_unicode(compiler, false);
  return compiler;
}

static struct SassGetOpt* new_parser(struct SassCompiler* compiler)
{
  struct SassGetOpt* parser = sass_make_getopt(compiler);
  assert(parser != NULL);
  return parser;
}

static void parse_args(struct SassGetOpt* parser, const char* const* args, size_t count)
{
  size_t i;
  for (i = 0; i < count; ++i) sass_getopt_parse(parser, args[i]);
}

static void check_custom_options_and_cli_arguments(void)
{
  struct OptionState callbacks = { 0 };
  struct SassCompiler* compiler = new_compiler();
  struct SassGetOpt* parser = new_parser(compiler);
  const char* args[] = { "--label", "--beacon", "-k", "token-value",
    "--label=chosen", "--no-beacon", "--format", "source.scss", "result.css" };
  char* help;
  const struct SassImport* input;

  state = &callbacks;
  sass_getopt_register_option(parser, 'b', "beacon", "Toggle a test flag.",
    true, NULL, false, NULL, NULL, record_boolean);
  sass_getopt_register_option(parser, 'k', "key", "Set a required test value.",
    false, "VALUE", false, NULL, NULL, record_string);
  sass_getopt_register_option(parser, 'L', "label", "Set an optional test label.",
    false, "VALUE", true, "fallback", NULL, record_string);
  sass_getopt_populate_options(parser);
  sass_getopt_populate_arguments(parser);
  help = sass_getopt_get_help(parser);
  assert(help != NULL && strstr(help, "--label") != NULL);
  assert(strstr(help, "[no-]beacon") != NULL);
  sass_free_c_string(help);
  parse_args(parser, args, sizeof(args) / sizeof(args[0]));
  sass_delete_getopt(parser);

  assert(sass_compiler_get_status(compiler) == 0);
  assert(callbacks.booleans == 2 && callbacks.boolean_values[0]);
  assert(!callbacks.boolean_values[1]);
  assert(callbacks.strings == 3);
  assert(strcmp(callbacks.values[0], "fallback") == 0);
  assert(strcmp(callbacks.values[1], "token-value") == 0);
  assert(strcmp(callbacks.values[2], "chosen") == 0);
  input = sass_compiler_get_entry_point(compiler);
  assert(input != NULL && strcmp(sass_import_get_imp_path(input), "source.scss") == 0);
  assert(strcmp(sass_compiler_get_output_path(compiler), "result.css") == 0);
  assert(sass_compiler_get_suppress_stderr(compiler));
  state = NULL;
  sass_delete_compiler(compiler);
}

static void check_default_options_affect_compilation(void)
{
  struct SassCompiler* compiler = new_compiler();
  struct SassGetOpt* parser = new_parser(compiler);
  struct SassImport* input;
  const char* args[] = { "--style=compressed", "--precision=3", "--format=scss",
    "--quiet", "--no-term-colors" };

  sass_getopt_populate_options(parser);
  parse_args(parser, args, sizeof(args) / sizeof(args[0]));
  sass_delete_getopt(parser);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(sass_compiler_get_suppress_stderr(compiler));
  input = test_content_import(".a { x: 1.23456px; }", "style.scss");
  assert(input != NULL);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(sass_compiler_get_output_string(compiler) != NULL);
  assert(strstr(sass_compiler_get_output_string(compiler), "1.235px") != NULL);
  sass_delete_compiler(compiler);
}

static void check_stdin_argument(void)
{
  struct SassCompiler* compiler = new_compiler();
  struct SassGetOpt* parser = new_parser(compiler);
  const char* args[] = { "--", "output.css" };
  const char* source = ".stdin-test { value: from-stdin; }\n";
  const struct SassImport* input;
  FILE* fixture = tmpfile();
  int stdin_fd = test_fileno(stdin);
  int saved_stdin = test_dup(stdin_fd);
  assert(fixture != NULL && saved_stdin >= 0);
  assert(fwrite(source, 1, strlen(source), fixture) == strlen(source));
  assert(fflush(fixture) == 0);
  rewind(fixture);
  assert(test_dup2(test_fileno(fixture), stdin_fd) == stdin_fd);
  clearerr(stdin);

  sass_getopt_populate_arguments(parser);
  parse_args(parser, args, sizeof(args) / sizeof(args[0]));
  sass_delete_getopt(parser);
  assert(test_dup2(saved_stdin, stdin_fd) == stdin_fd);
  assert(test_close(saved_stdin) == 0);
  assert(fclose(fixture) == 0);
  clearerr(stdin);
  assert(sass_compiler_get_status(compiler) == 0);
  input = sass_compiler_get_entry_point(compiler);
  assert(input != NULL && strcmp(sass_import_get_imp_path(input), "stream://stdin") == 0);
  assert(strcmp(sass_compiler_get_output_path(compiler), "output.css") == 0);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(sass_compiler_get_output_string(compiler) != NULL);
  assert(strstr(sass_compiler_get_output_string(compiler), "value: from-stdin") != NULL);
  sass_delete_compiler(compiler);
}

static void check_optional_enum_default(void)
{
  struct SassCompiler* compiler = new_compiler();
  struct SassGetOpt* parser = new_parser(compiler);
  const char* args[] = { "--format" };

  sass_getopt_populate_options(parser);
  parse_args(parser, args, 1);
  sass_delete_getopt(parser);
  assert(sass_compiler_get_status(compiler) == 0);
  sass_delete_compiler(compiler);
}

static void assert_option_error(const char* const* args, size_t count,
  bool populate_arguments, const char* expected)
{
  struct SassCompiler* compiler = new_compiler();
  struct SassGetOpt* parser = new_parser(compiler);
  const char* message;

  sass_getopt_populate_options(parser);
  if (populate_arguments) sass_getopt_populate_arguments(parser);
  parse_args(parser, args, count);
  sass_delete_getopt(parser);
  if (sass_compiler_get_status(compiler) == 0)
    fprintf(stderr, "Expected getopt error '%s' for '%s'\n", expected, args[0]);
  assert(sass_compiler_get_status(compiler) != 0);
  message = sass_error_get_string(sass_compiler_get_error(compiler));
  assert(message != NULL && strstr(message, expected) != NULL);
  sass_delete_compiler(compiler);
}

static void check_option_errors(void)
{
  const char* unknown[] = { "--not-a-real-option" };
  const char* bad_enum[] = { "--style=unknown" };
  const char* ambiguous_enum[] = { "--style=comp" };
  const char* bad_precision[] = { "--precision=not-an-integer" };
  const char* missing_option_value[] = { "--precision" };
  const char* extra_argument[] = { "input.scss", "output.css", "extra.scss" };
  const char* boolean_assignment[] = { "--quiet=true" };

  assert_option_error(unknown, 1, false, "unrecognized option");
  assert_option_error(bad_enum, 1, false, "enum 'unknown'");
  assert_option_error(ambiguous_enum, 1, false, "is ambiguous");
  assert_option_error(bad_precision, 1, false, "not a valid integer");
  assert_option_error(missing_option_value, 1, false, "requires an argument");
  assert_option_error(NULL, 0, true, "missing required argument");
  assert_option_error(extra_argument, 3, true, "extra argument");
  assert_option_error(boolean_assignment, 1, false, "doesn't allow an argument");
}

int main(void)
{
  TEST_BEGIN();
  TEST_RUN(check_custom_options_and_cli_arguments());
  TEST_RUN(check_default_options_affect_compilation());
  TEST_RUN(check_stdin_argument());
  TEST_RUN(check_optional_enum_default());
  TEST_RUN(check_option_errors());
  return TEST_END();
}
