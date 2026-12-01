#include <sass.h>

#include <cassert>
#include <cstring>

int main()
{
  SassCompiler* compiler = sass_make_compiler();
  SassImport* input = sass_make_content_import(
    "@use \"sass:string\"; .test {"
    "a: string.insert(\"abc\", \"X\", 0);"
    "b: string.insert(\"abc\", \"X\", 2);"
    "c: string.insert(\"abc\", \"X\", -1);"
    "d: string.insert(\"abc\", \"X\", -2);"
    "e: string.insert(\"abc\", \"X\", -99);"
    "f: string.insert(\"abc\", \"X\", 99);"
    "g: string.insert(\"a\\e9 z\", \"X\", -2); }", "test.scss");
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  const char* output = sass_compiler_get_output_string(compiler);
  assert(output);
  assert(std::strstr(output, "a: \"Xabc\";"));
  assert(std::strstr(output, "b: \"aXbc\";"));
  assert(std::strstr(output, "c: \"abcX\";"));
  assert(std::strstr(output, "d: \"abXc\";"));
  assert(std::strstr(output, "e: \"Xabc\";"));
  assert(std::strstr(output, "f: \"abcX\";"));
  assert(std::strstr(output, "g: \"a\xC3\xA9Xz\";"));
  sass_delete_compiler(compiler);
}
