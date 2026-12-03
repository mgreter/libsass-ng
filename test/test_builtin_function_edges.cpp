#include "content_helpers.h"
#include "../src/fn_colors.hpp"
#include "../src/ast_colors.hpp"
#include "../src/ast_values.hpp"
#include "../src/logger.hpp"
#include <sass.h>

#include <cassert>
#include <cstring>
#include <stdexcept>

using namespace Sass;

typedef Value* (*ColorFunction)(const sass::string&, const ValueVector&,
                                const SourceSpan&, Logger&, bool);

static void check_raw_color(ColorFunction fn, const char* name,
                            const ColorSpace& space)
{
  SourceSpan span;
  Logger logger;
  ValueVector channels = {
    SASS_MEMORY_NEW(Number, span, 120),
    SASS_MEMORY_NEW(Number, span, 50),
    SASS_MEMORY_NEW(Number, span, 25)
  };
  ValueObj color = fn(name, channels, span, logger, false);
  assert(color->isaColor());
  Color* c = color->isaColor();
  assert(c->space() == space);
  assert(c->getChannel0() == 120);
  assert(c->getChannel1() == 50);
  assert(c->getChannel2() == 25);
  assert(c->getAlpha() == 1);

  channels.push_back(SASS_MEMORY_NEW(Number, span, 0.25));
  color = fn(name, channels, span, logger, true);
  c = color->isaColor();
  assert(c && c->space() == space);
  assert(c->getChannel0() == 120 && c->getChannel1() == 50);
  assert(c->getChannel2() == 25 && c->getAlpha() == 0.25);

  channels[0] = SASS_MEMORY_NEW(String, span, "var(--channel)");
  ValueObj css = fn(name, channels, span, logger, false);
  assert(css->isaString());
  assert(css->isaString()->value() == sass::string(name) + "(var(--channel), 50, 25, 0.25)");
  bool threw = false;
  try {
    ValueObj invalid = fn(name, channels, span, logger, true);
  } catch (const std::runtime_error& error) {
    threw = sass::string(error.what()).find("number") != sass::string::npos;
  }
  assert(threw);
  channels.pop_back();
  css = fn(name, channels, span, logger, false);
  assert(css->isaString()->value() == sass::string(name) + "(var(--channel), 50, 25)");
}

static void check_hwb()
{
  SourceSpan span;
  Logger logger;
  ValueVector channels = {
    SASS_MEMORY_NEW(Number, span, 120),
    SASS_MEMORY_NEW(Number, span, 20, "%"),
    SASS_MEMORY_NEW(Number, span, 30, "%")
  };
  ValueObj value = Functions::hwbFn("hwb", channels, span, logger, false);
  Color* color = value->isaColor();
  assert(color && color->space() == ColorSpaces::hwb);
  assert(color->getChannel0() == 120 && color->getChannel1() == 20);
  assert(color->getChannel2() == 30 && color->getAlpha() == 1);
  channels.push_back(SASS_MEMORY_NEW(Number, span, 150, "%"));
  value = Functions::hwbFn("hwb", channels, span, logger, true);
  color = value->isaColor();
  assert(color && color->getAlpha() == 1);
  channels[3] = SASS_MEMORY_NEW(Number, span, -10, "%");
  value = Functions::hwbFn("hwb", channels, span, logger, true);
  assert(value->isaColor()->getAlpha() == 0);
  channels[0] = SASS_MEMORY_NEW(String, span, "var(--hue)");
  value = Functions::hwbFn("hwb", channels, span, logger, false);
  assert(value->isaString());
  assert(value->isaString()->value() == "hwb(var(--hue), 20%, 30%, -10%)");
  bool threw = false;
  try {
    value = Functions::hwbFn("hwb", channels, span, logger, true);
  } catch (const std::runtime_error& error) {
    threw = sass::string(error.what()).find("number") != sass::string::npos;
  }
  assert(threw);
}

static SassCompiler* compile_sass(const char* source)
{
  SassCompiler* compiler = sass_make_compiler();
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  sass_compiler_set_suppress_stderr(compiler, true);
  SassImport* input = test_content_import(source, "builtin-edges.scss");
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  if (!sass_compiler_get_status(compiler)) sass_compiler_compile(compiler);
  if (!sass_compiler_get_status(compiler)) sass_compiler_render(compiler);
  return compiler;
}

static void check_registered_colors()
{
  // These namespaced constructors are LibSass extensions. The channel results
  // were also compared with Dart Sass's corresponding global constructors.
  const char* source =
    "@use 'sass:color'; a {"
    "r1: color.channel(color.rgb(1 2 3), 'red');"
    "r2: color.channel(color.rgb(red, .5), 'alpha');"
    "r3: color.channel(color.rgb(1, 2, 3), 'red');"
    "r4: color.channel(color.rgb(1, 2, 3, .5), 'alpha');"
    "a1: color.channel(color.rgba(1 2 3), 'red');"
    "a2: color.channel(color.rgba(red, .5), 'alpha');"
    "a3: color.channel(color.rgba(1, 2, 3), 'red');"
    "a4: color.channel(color.rgba(1, 2, 3, .5), 'alpha');"
    "h1: color.channel(color.hsl(0 100% 50%), 'hue');"
    "h3: color.channel(color.hsl(120, 100%, 50%), 'hue');"
    "h4: color.channel(color.hsl(120, 100%, 50%, .5), 'alpha');"
    "s1: color.channel(color.hsla(0 100% 50%), 'hue');"
    "s3: color.channel(color.hsla(120, 100%, 50%), 'hue');"
    "s4: color.channel(color.hsla(120, 100%, 50%, .5), 'alpha'); }";
  const char* expected =
    "a {\n  r1: 1;\n  r2: 0.5;\n  r3: 1;\n  r4: 0.5;\n"
    "  a1: 1;\n  a2: 0.5;\n  a3: 1;\n  a4: 0.5;\n"
    "  h1: 0deg;\n  h3: 120deg;\n  h4: 0.5;\n"
    "  s1: 0deg;\n  s3: 120deg;\n  s4: 0.5;\n}\n";
  SassCompiler* compiler = compile_sass(source);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(std::strcmp(sass_compiler_get_output_string(compiler), expected) == 0);
  sass_delete_compiler(compiler);

  const char* errors[] = {
    "@use 'sass:color'; a { x: color.hsl(0, 100%); }",
    "@use 'sass:color'; a { x: color.hsla(0, 100%); }"
  };
  for (const char* input : errors) {
    compiler = compile_sass(input);
    assert(sass_compiler_get_status(compiler) != 0);
    assert(std::strstr(sass_error_get_string(sass_compiler_get_error(compiler)),
                       "Only 1 argument allowed, but 2 were passed."));
    sass_delete_compiler(compiler);
  }
}

static void check_cross_space_and_abs()
{
  SassCompiler* compiler = compile_sass(
    "@use 'sass:color'; @use 'sass:meta';"
    "a { same: color.same(color(xyz-d65 0 0 0), black);"
    "abs: meta.call(meta.get-function('abs'), -50%); }");
  assert(sass_compiler_get_status(compiler) == 0);
  assert(std::strcmp(sass_compiler_get_output_string(compiler),
                     "a {\n  same: true;\n  abs: 50%;\n}\n") == 0);
  const char* warning = sass_compiler_get_warn_string(compiler);
  assert(warning && std::strstr(warning,
    "Passing percentage units to the global abs() function is deprecated."));
  assert(std::strstr(warning, "To preserve current behavior: math.abs(-50%)"));
  assert(std::strstr(warning, "To emit a CSS abs() now: abs(#{-50%})"));
  sass_delete_compiler(compiler);
}

static void check_map_merge_errors()
{
  const char* sources[] = {
    "@use 'sass:map'; a { x: map.merge((a: 1)); }",
    "@use 'sass:map'; a { x: map.merge((a: 1), x, $args: ()); }"
  };
  const char* messages[] = {
    "Expected $args to contain a key.",
    "Expected $args to contain a map."
  };
  for (size_t i = 0; i < 2; ++i) {
    SassCompiler* compiler = compile_sass(sources[i]);
    assert(sass_compiler_get_status(compiler) != 0);
    assert(std::strcmp(sass_error_get_string(sass_compiler_get_error(compiler)),
                       messages[i]) == 0);
    sass_delete_compiler(compiler);
  }
}

int main()
{
  TEST_BEGIN();
  TEST_RUN(check_raw_color(Functions::rgbFn2, "rgb", ColorSpaces::rgb));
  TEST_RUN(check_raw_color(Functions::hslFn2, "hsl", ColorSpaces::hsl));
  TEST_RUN(check_raw_color(Functions::hwbFn2, "hwb", ColorSpaces::hwb));
  TEST_RUN(check_hwb());
  TEST_RUN(check_registered_colors());
  TEST_RUN(check_cross_space_and_abs());
  TEST_RUN(check_map_merge_errors());
  return TEST_END();
}
