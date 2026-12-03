#include "content_helpers.h"
#include <sass.h>

#include <cassert>
#include <cstring>

int main()
{
  TEST_BEGIN();
  SassCompiler* compiler = sass_make_compiler();
  SassImport* input = test_content_import(
    "@use \"sass:list\";"
    "@function collect($a, $rest...) { @return list.length($rest); }"
    "@mixin m($a, $rest...) { value: $rest; }"
    ".test { x: collect(1, 2, 3); y: collect(1); @include m(1, 4, 5); }",
    "test.scss");
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  const char* output = sass_compiler_get_output_string(compiler);
  TEST_CASE("variadic functions collect remaining arguments", [&] {
    assert(sass_compiler_get_status(compiler) == 0);
    assert(output);
    assert(std::strstr(output, "x: 2;"));
    assert(std::strstr(output, "y: 0;"));
  });
  TEST_CASE("variadic mixins expose remaining arguments as a list", [&] {
    assert(std::strstr(output, "value: 4, 5;"));
  });
  sass_delete_compiler(compiler);
  return TEST_END();
}
