#include "content_helpers.h"
#include <sass.h>

#include <cassert>
#include <cstring>

int main()
{
  TEST_BEGIN();
  SassCompiler* compiler = sass_make_compiler();
  SassImport* input = test_content_import(
    "@use \"sass:selector\"; .test {"
    "a: selector.is-superselector(\".a\", \".a.b\");"
    "b: selector.is-superselector(\".a.b\", \".a\");"
    "c: selector.is-superselector(\".a::before\", \".a.b::before\");"
    "d: selector.is-superselector(\".a > .b\", \".a .b\");"
    "e: selector.is-superselector(\".a .b\", \".a > .b\");"
    "f: selector.is-superselector(\".a ~ .b\", \".a .c .b\");"
    "g: selector.is-superselector(\"[data=x i]\", \"[data=x i]\");"
    "h: selector.is-superselector(\"[data=x i]\", \"[data=x s]\"); }"
    ".a.b, .c .a { color: red; } .d { @extend .a; } .e { @extend .d; }",
    "test.scss");
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  const char* output = sass_compiler_get_output_string(compiler);
  TEST_CASE("superselector comparisons respect compound selectors", [&] {
    assert(sass_compiler_get_status(compiler) == 0);
    assert(output);
    assert(std::strstr(output, "a: true;"));
    assert(std::strstr(output, "b: false;"));
    assert(std::strstr(output, "c: true;"));
    assert(std::strstr(output, "d: false;"));
    assert(std::strstr(output, "e: true;"));
    assert(std::strstr(output, "f: false;"));
    assert(std::strstr(output, "g: true;"));
    assert(std::strstr(output, "h: false;"));
  });
  TEST_CASE("selector extensions compose through chained superselectors", [&] {
    assert(std::strstr(output, ".a.b, .b.d, .b.e, .c .a, .c .d, .c .e"));
  });
  sass_delete_compiler(compiler);
  return TEST_END();
}
