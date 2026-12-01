#include <sass.h>

#include <cassert>
#include <cstring>

int main()
{
  SassCompiler* compiler = sass_make_compiler();
  SassImport* input = sass_make_content_import(
    "@use \"sass:selector\"; .test {"
    "a: selector.is-superselector(\".a\", \".a.b\");"
    "b: selector.is-superselector(\".a.b\", \".a\");"
    "c: selector.is-superselector(\".a::before\", \".a.b::before\");"
    "d: selector.is-superselector(\".a > .b\", \".a .b\");"
    "e: selector.is-superselector(\".a .b\", \".a > .b\");"
    "f: selector.is-superselector(\".a ~ .b\", \".a .c .b\"); }",
    "test.scss");
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  const char* output = sass_compiler_get_output_string(compiler);
  assert(output);
  assert(std::strstr(output, "a: true;"));
  assert(std::strstr(output, "b: false;"));
  assert(std::strstr(output, "c: true;"));
  assert(std::strstr(output, "d: false;"));
  assert(std::strstr(output, "e: true;"));
  assert(std::strstr(output, "f: false;"));
  sass_delete_compiler(compiler);
}
