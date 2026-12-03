#include <sass.h>
#include <sass/vfs.h>

#include <cassert>
#include <cstdio>
#include <cstring>

static void nested_import_callable_scope()
{
  static const char input_source[] =
    "a {\n"
    "  @import \"other\";\n"
    "  x: one();\n"
    "  y: two();\n"
    "  @include first;\n"
    "  @include second;\n"
    "}\n";
  static const char imported_source[] =
    "@function one() { @return 1; }\n"
    "@function two() { @return 2; }\n"
    "@mixin first { first: 3; }\n"
    "@mixin second { second: 4; }\n";
  static const char expected[] =
    "a {\n"
    "  x: 1;\n"
    "  y: 2;\n"
    "  first: 3;\n"
    "  second: 4;\n"
    "}\n";

  SassVfs* vfs = sass_vfs_create();
  SassCompiler* compiler = sass_make_compiler();
  assert(vfs && compiler);
  assert(sass_vfs_file_copy(vfs, "/nested-import/input.scss",
    input_source, sizeof(input_source) - 1, NULL, NULL) == SASS_VFS_OK);
  assert(sass_vfs_file_copy(vfs, "/nested-import/_other.scss",
    imported_source, sizeof(imported_source) - 1, NULL, NULL) == SASS_VFS_OK);
  assert(sass_compiler_set_vfs(compiler, vfs) == SASS_VFS_OK);

  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_logger_colors(compiler, false);
  sass_compiler_set_logger_unicode(compiler, false);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  sass_compiler_set_work_directory(compiler, "/nested-import");
  SassImport* input = sass_make_file_import("input.scss");
  assert(input);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);

  if (sass_compiler_get_status(compiler) != 0) {
    const SassError* error = sass_compiler_get_error(compiler);
    std::fprintf(stderr, "%s\n", error ? sass_error_get_formatted(error) : "unknown Sass error");
  }
  assert(sass_compiler_get_status(compiler) == 0);
  const char* output = sass_compiler_get_output_string(compiler);
  assert(output && std::strcmp(output, expected) == 0);

  sass_delete_compiler(compiler);
  sass_vfs_delete(vfs);
}

int main()
{
  TEST_BEGIN();
  TEST_RUN(nested_import_callable_scope());
  return TEST_END();
}
