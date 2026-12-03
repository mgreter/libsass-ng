#include "content_helpers.h"
#include <sass.h>

#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

static void check(const char* source, const char* expected)
{
  SassCompiler* compiler = sass_make_compiler();
  const std::string testFile = __FILE__;
  const size_t separator = testFile.find_last_of("/\\");
  const std::string directory = separator == std::string::npos ? "" : testFile.substr(0, separator + 1);
  const std::string path = directory + "module-comment-fixtures/test.scss";
  SassImport* input = test_content_import(source, path.c_str());
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  if (sass_compiler_get_status(compiler) != 0)
    std::fprintf(stderr, "%s\n", sass_error_get_formatted(sass_compiler_get_error(compiler)));
  assert(sass_compiler_get_status(compiler) == 0);
  const char* output = sass_compiler_get_output_string(compiler);
  if (output && std::strcmp(output, expected) != 0) std::fprintf(stderr, "Actual output:\n%s\n", output);
  assert(output && std::strcmp(output, expected) == 0);
  sass_delete_compiler(compiler);
}

int main()
{
  TEST_BEGIN();
  TEST_RUN(check("/* before */ @use \"upstream\"; @use \"midstream\";",
    "/* before */\na {\n  b: c;\n}\n"));
  TEST_RUN(check("/* first */\n/* second */\n@forward \"upstream\"; @use \"midstream\";",
    "/* first */\n/* second */\na {\n  b: c;\n}\n"));
  TEST_RUN(check("/* first */ @use \"upstream\"; /* second */ @use \"midstream\"; @import url(\"late.css\");",
    "/* first */\n@import url(\"late.css\");\na {\n  b: c;\n}\n\n/* second */\n"));
  return TEST_END();
}
