#include <sass.h>

#include <cassert>
#include <cstring>

int main()
{
  SassCompiler* compiler = sass_make_compiler();
  SassImport* input = sass_make_content_import(
    ".test { a: #0af; b: #1234; c: #12abEF; d: #12abef80; e: #0000; f: #ffffffff; }",
    "test.scss");
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  const char* output = sass_compiler_get_output_string(compiler);
  assert(output);
  assert(std::strstr(output, "a: #0af;"));
  assert(std::strstr(output, "b: rgba(17, 34, 51, 0.2666666667);"));
  assert(std::strstr(output, "c: #12abEF;"));
  assert(std::strstr(output, "d: rgba(18, 171, 239, 0.5019607843);"));
  assert(std::strstr(output, "e: rgba(0, 0, 0, 0);"));
  assert(std::strstr(output, "f: white;"));
  sass_delete_compiler(compiler);
}
