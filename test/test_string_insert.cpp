#include "content_helpers.h"
#include <sass.h>

#include <cassert>
#include <cstring>

int main()
{
  TEST_BEGIN();
  SassCompiler* compiler = sass_make_compiler();
  SassImport* input = test_content_import(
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
  const char* output = sass_compiler_get_output_string(compiler);
  TEST_CASE("string insertion uses one-based positive positions", [&] {
    assert(sass_compiler_get_status(compiler) == 0);
    assert(output);
    assert(std::strstr(output, "a: \"Xabc\";"));
    assert(std::strstr(output, "b: \"aXbc\";"));
  });
  TEST_CASE("string insertion supports negative and out-of-range positions", [&] {
    assert(std::strstr(output, "c: \"abcX\";"));
    assert(std::strstr(output, "d: \"abXc\";"));
    assert(std::strstr(output, "e: \"Xabc\";"));
    assert(std::strstr(output, "f: \"abcX\";"));
  });
  TEST_CASE("string insertion respects Unicode code points", [&] {
    assert(std::strstr(output, "g: \"a\xC3\xA9Xz\";"));
  });
  sass_delete_compiler(compiler);
  return TEST_END();
}
