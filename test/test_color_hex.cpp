#include "content_helpers.h"
#include <sass.h>

#include <cassert>
#include <cstring>

int main()
{
  TEST_BEGIN();
  SassCompiler* compiler = sass_make_compiler();
  SassImport* input = test_content_import(
    "@use \"sass:color\"; .test { a: #0af; b: #1234; c: #12abEF; d: #12abef80; e: #0000; f: #ffffffff;"
    "g: color.change(#123456, $red: 255); h: color.adjust(#123456, $red: 10);"
    "i: color.scale(#123456, $red: 50%); }",
    "test.scss");
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  const char* output = sass_compiler_get_output_string(compiler);
  TEST_CASE("hex color parsing preserves short and case-sensitive forms", [&] {
    assert(sass_compiler_get_status(compiler) == 0);
    assert(output);
    assert(std::strstr(output, "a: #0af;"));
    assert(std::strstr(output, "c: #12abEF;"));
  });
  TEST_CASE("hex alpha channels serialize as rgba", [&] {
    assert(std::strstr(output, "b: rgba(17, 34, 51, 0.2666666667);"));
    assert(std::strstr(output, "d: rgba(18, 171, 239, 0.5019607843);"));
    assert(std::strstr(output, "e: rgba(0, 0, 0, 0);"));
    assert(std::strstr(output, "f: white;"));
  });
  TEST_CASE("color channel changes serialize expected hex and rgb values", [&] {
    assert(std::strstr(output, "g: #ff3456;"));
    assert(std::strstr(output, "h: #1c3456;"));
    assert(std::strstr(output, "i: rgb(53.5294117647%, 20.3921568627%, 33.7254901961%);"));
  });
  sass_delete_compiler(compiler);
  return TEST_END();
}
