#include <sass.h>

#include <cassert>
#include <cstring>

int main()
{
  SassCompiler* compiler = sass_make_compiler();
  SassImport* input = sass_make_content_import(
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
  assert(sass_compiler_get_status(compiler) == 0);
  const char* output = sass_compiler_get_output_string(compiler);
  assert(output);
  assert(std::strstr(output, "x: 2;"));
  assert(std::strstr(output, "y: 0;"));
  assert(std::strstr(output, "value: 4, 5;"));
  sass_delete_compiler(compiler);
}
