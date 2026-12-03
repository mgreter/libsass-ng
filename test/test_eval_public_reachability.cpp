#include "content_helpers.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sass.h>

struct Fixture {
  const char* path;
  const char* source;
};

class FixtureFiles {
public:
  FixtureFiles(const Fixture* fixtures, size_t count) : fixtures_(fixtures), count_(count) {
    for (size_t i = 0; i < count_; ++i) {
      FILE* file = std::fopen(fixtures_[i].path, "wx");
      assert(file);
      if (!file) std::abort();
      int result = std::fputs(fixtures_[i].source, file);
      int closed = std::fclose(file);
      assert(result >= 0 && closed == 0);
      if (result < 0 || closed != 0) std::abort();
    }
  }
  ~FixtureFiles() {
    for (size_t i = 0; i < count_; ++i) {
      int result = std::remove(fixtures_[i].path);
      assert(result == 0);
      (void)result;
    }
  }
private:
  const Fixture* fixtures_;
  size_t count_;
};

static void check(const char* source, const char* expected_error)
{
  SassCompiler* compiler = sass_make_compiler();
  SassImport* input = test_content_import(source, "eval-public-entry.scss");
  assert(compiler && input);
  sass_compiler_set_suppress_stderr(compiler, 1);
  sass_compiler_set_logger_colors(compiler, 0);
  sass_compiler_set_logger_unicode(compiler, 0);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  const SassError* error = sass_compiler_get_error(compiler);
  assert(sass_compiler_get_status(compiler) == 1 && error);
  assert(std::strcmp(sass_error_get_string(error), expected_error) == 0);
  assert(sass_compiler_get_warn_string(compiler) == NULL);
  sass_delete_compiler(compiler);
}

int main()
{
  static const Fixture fixtures[] = {
    {"eval-public-a.scss", "$x: 1 !default;"},
    {"eval-public-b.scss", "@forward 'eval-public-d'; $x: 2 !default;"},
    {"eval-public-c.scss", "@use 'eval-public-a' with ($y: 3); $z: 1 !default;"},
    {"eval-public-d.scss", "@forward 'eval-public-c' with ($z: 1);"}
  };
  FixtureFiles files(fixtures, sizeof(fixtures) / sizeof(fixtures[0]));

  TEST_BEGIN();
  TEST_RUN(check("@use 'eval-public-a'; @use 'eval-public-b' with ($x: 2);",
    "This module was already loaded, so it can't be configured using \"with\"."));
  return TEST_END();
}
