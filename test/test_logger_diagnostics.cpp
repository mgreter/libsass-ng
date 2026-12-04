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
  TEST_CASE("global builtin warnings follow argument binding", [] {
    struct Case { const char* input; const char* error; bool warning; };
    const Case cases[] = {
      {"a { b: darken(red); }", "Missing argument $amount.", false},
      {"a { b: darken(red, 1%, 2%); }", "Only 2 arguments allowed", false},
      {"a { b: darken(1, 2%); }", "$color: 1 is not a color.", true},
      {"a { b: get-function(); }", "Missing argument $name.", false},
      {"a { b: round(0, \"0\"); }", "Only 1 argument allowed", false},
      {"a { b: darken(red, 1%); }", NULL, true},
      {"@use 'sass:color'; a { b: color.adjust(1, $lightness: 2%); }", "$color: 1 is not a color.", false}
    };
    for (const Case& test : cases) {
      SassCompiler* compiler = sass_make_compiler();
      SassImport* input = test_content_import(test.input, "test.scss");
      TEST_REQUIRE(compiler != NULL && input != NULL, "compiler and input allocated");
      sass_compiler_set_suppress_stderr(compiler, true);
      sass_compiler_set_logger_colors(compiler, false);
      sass_compiler_set_logger_unicode(compiler, false);
      sass_compiler_set_entry_point(compiler, input);
      sass_delete_import(input);
      sass_compiler_parse(compiler);
      if (!sass_compiler_get_status(compiler)) sass_compiler_compile(compiler);
      if (test.error) {
        TEST_REQUIRE(sass_compiler_get_status(compiler) != 0, "expected error");
        TEST_REQUIRE(std::strstr(sass_error_get_string(sass_compiler_get_error(compiler)), test.error), test.error);
      } else {
        TEST_REQUIRE(sass_compiler_get_status(compiler) == 0, "expected success");
      }
      const char* warnings = sass_compiler_get_warn_string(compiler);
      bool has_global = warnings && std::strstr(warnings, "[global-builtin]");
      TEST_REQUIRE(has_global == test.warning, "global warning timing");
      sass_delete_compiler(compiler);
    }
  });
  TEST_CASE("color opacity warnings match module dispatch", [] {
    struct Case { const char* input; const char* error; bool warning; };
    const Case cases[] = {
      {"@use 'sass:color'; a { b: color.alpha(1); }", "$color: 1 is not a color.", true},
      {"@use 'sass:color'; a { b: color.alpha(\"c=d\"); }", "$color: \"c=d\" is not a color.", true},
      {"@use 'sass:color'; a { b: color.alpha(cd); }", "$color: cd is not a color.", true},
      {"@use 'sass:color'; a { b: color.opacity(var(--c)); }", "$color: var(--c) is not a color.", true},
      {"@use 'sass:color'; a { b: color.alpha(color(display-p3 1 0 0)); }", "color.alpha() is only supported for legacy colors.", false},
      {"@use 'sass:color'; a { b: color.alpha(c=d); }", NULL, false},
      {"@use 'sass:color'; a { b: color.alpha(red); }", NULL, true},
      {"@use 'sass:color'; a { b: color.opacity(red); }", NULL, true}
    };
    for (const Case& test : cases) {
      SassCompiler* compiler = sass_make_compiler();
      SassImport* input = test_content_import(test.input, "test.scss");
      TEST_REQUIRE(compiler != NULL && input != NULL, "compiler and input allocated");
      sass_compiler_set_suppress_stderr(compiler, true);
      sass_compiler_set_logger_colors(compiler, false);
      sass_compiler_set_logger_unicode(compiler, false);
      sass_compiler_set_entry_point(compiler, input);
      sass_delete_import(input);
      sass_compiler_parse(compiler);
      if (!sass_compiler_get_status(compiler)) sass_compiler_compile(compiler);
      if (test.error) {
        TEST_REQUIRE(sass_compiler_get_status(compiler) != 0, "expected error");
        TEST_REQUIRE(std::strstr(sass_error_get_string(sass_compiler_get_error(compiler)), test.error), test.error);
      } else {
        TEST_REQUIRE(sass_compiler_get_status(compiler) == 0, "expected success");
      }
      const char* warnings = sass_compiler_get_warn_string(compiler);
      bool has_warning = warnings && std::strstr(warnings, "[color-opacity]");
      TEST_REQUIRE(has_warning == test.warning, "color opacity warning timing");
      sass_delete_compiler(compiler);
    }
  });
  return TEST_END();
}
