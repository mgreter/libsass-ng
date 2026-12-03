#include "content_helpers.h"
#include <sass.h>

#include <cassert>
#include <cstring>

int main()
{
  TEST_BEGIN();
  TEST_CASE("formatted compiler diagnostics include source context", [] {
    SassCompiler* compiler = sass_make_compiler();
    sass_compiler_set_logger_colors(compiler, false);
    sass_compiler_set_logger_unicode(compiler, false);
    SassImport* input = test_content_import(".a { x: (); }", "test.scss");
    sass_compiler_set_entry_point(compiler, input);
    sass_delete_import(input);
    sass_compiler_parse(compiler);
    sass_compiler_compile(compiler);
    sass_compiler_render(compiler);
    assert(sass_compiler_get_status(compiler) != 0);
    const SassError* error = sass_compiler_get_error(compiler);
    assert(error);
    const char* text = sass_error_get_formatted(error);
    assert(text && std::strstr(text, "isn't a valid CSS value"));
    assert(std::strstr(text, ".a { x: (); }"));
    assert(std::strstr(text, "^^"));
    assert(std::strstr(text, "root stylesheet"));
    sass_delete_compiler(compiler);
  });
  return TEST_END();
}
