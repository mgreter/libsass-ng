#include "content_helpers.h"
#include "test.h"
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sass.h>

static void near(double actual, double expected)
{
  assert(fabs(actual - expected) < 0.0001);
}

static void check_direct(void)
{
  struct SassValue* color = sass_make_color(12.5, 34, 56, 0.25);
  struct SassValue* other = sass_make_number(1, "");
  struct SassValue* copy;
  assert(color && sass_value_is_color(color));
  assert(sass_value_get_tag(color) == SASS_COLOR);
  assert(!sass_value_is_null(color));
  assert(!sass_value_is_color(other));
  near(sass_color_get_r(color), 12.5);
  near(sass_color_get_g(color), 34);
  near(sass_color_get_b(color), 56);
  near(sass_color_get_a(color), 0.25);
  copy = sass_clone_value(color);
  assert(copy && sass_value_is_color(copy));
  sass_color_set_r(color, -20);
  sass_color_set_g(color, 300);
  sass_color_set_b(color, 42.5);
  sass_color_set_a(color, 1.5);
  near(sass_color_get_r(color), -20);
  near(sass_color_get_g(color), 300);
  near(sass_color_get_b(color), 42.5);
  near(sass_color_get_a(color), 1.5);
  near(sass_color_get_r(copy), 12.5);
  near(sass_color_get_g(copy), 34);
  near(sass_color_get_b(copy), 56);
  near(sass_color_get_a(copy), 0.25);
  sass_delete_value(copy);
  sass_delete_value(other);
  sass_delete_value(color);
}

static void check_cached_hash(void)
{
  struct SassValue* color = sass_make_color(10, 20, 30, 0.5);
  struct SassValue* marker = sass_make_number(7, "");
  int channel;
  for (channel = 0; channel < 4; ++channel) {
    struct SassValue* old_map = sass_make_map();
    struct SassValue* new_map;
    struct SassValue* expected;
    struct SassValue* result;
    sass_map_set(old_map, color, marker);
    /* Release the map before changing its former key. */
    sass_delete_value(old_map);
    if (channel == 0) sass_color_set_r(color, 11);
    else if (channel == 1) sass_color_set_g(color, 21);
    else if (channel == 2) sass_color_set_b(color, 31);
    else sass_color_set_a(color, 0.75);
    expected = sass_make_color(11, channel >= 1 ? 21 : 20,
      channel >= 2 ? 31 : 30, channel >= 3 ? 0.75 : 0.5);
    new_map = sass_make_map();
    sass_map_set(new_map, expected, marker);
    result = sass_map_get(new_map, color);
    assert(result && sass_number_get_value(result) == 7);
    sass_delete_value(new_map);
    sass_delete_value(expected);
  }
  sass_delete_value(marker);
  sass_delete_value(color);
}

enum Mode { MODE_NAMED, MODE_HSL, MODE_MODERN, MODE_WIDE, MODE_MODERN_MISSING,
  MODE_MISSING, MODE_P3_MISSING, MODE_ALPHA, MODE_CREATED };
struct State { enum Mode mode; int calls; };

static struct SassValue* edit_color(struct SassValue* args,
  struct SassCompiler* compiler, void* cookie)
{
  struct State* state = (struct State*)cookie;
  struct SassValue* value = sass_list_at(args, 0);
  (void)compiler;
  ++state->calls;
  assert(sass_value_is_color(value));
  assert(sass_value_get_tag(value) == SASS_COLOR);
  switch (state->mode) {
    case MODE_NAMED:
      near(sass_color_get_r(value), 255);
      sass_color_set_r(value, 0);
      sass_color_set_b(value, 255);
      return value;
    case MODE_HSL:
      near(sass_color_get_r(value), 0);
      near(sass_color_get_g(value), 255);
      near(sass_color_get_b(value), 0);
      sass_color_set_r(value, 255);
      return value;
    case MODE_MODERN:
      near(sass_color_get_r(value), 25.5);
      near(sass_color_get_g(value), 51);
      near(sass_color_get_b(value), 76.5);
      near(sass_color_get_a(value), 0.5);
      sass_color_set_r(value, 51);
      sass_color_set_g(value, 25.5);
      sass_color_set_b(value, 102);
      sass_color_set_a(value, 0.75);
      return value;
    case MODE_WIDE: {
      double green = sass_color_get_g(value);
      double blue = sass_color_get_b(value);
      assert(sass_color_get_r(value) > 255);
      assert(green < 0 && blue < 0);
      sass_color_set_r(value, 120);
      near(sass_color_get_r(value), 120);
      near(sass_color_get_g(value), green);
      near(sass_color_get_b(value), blue);
      return value;
    }
    case MODE_MODERN_MISSING:
      near(sass_color_get_r(value), 25.5);
      near(sass_color_get_g(value), 0);
      near(sass_color_get_a(value), 0);
      sass_color_set_r(value, 51);
      return value;
    case MODE_P3_MISSING:
      near(sass_color_get_g(value), 0);
      near(sass_color_get_b(value), 0);
      sass_color_set_r(value, 80);
      return value;
    case MODE_ALPHA:
      sass_color_set_a(value, 0.5);
      return value;
    case MODE_MISSING:
      near(sass_color_get_r(value), 0);
      near(sass_color_get_g(value), 30);
      near(sass_color_get_b(value), 0);
      near(sass_color_get_a(value), 0);
      sass_color_set_r(value, 10);
      return value;
    case MODE_CREATED:
      return sass_make_color(10, 20, 30, 0.5);
  }
  assert(false);
  return NULL;
}

static void check_callback(enum Mode mode, const char* source, const char* expected)
{
  struct State state = { mode, 0 };
  struct SassCompiler* compiler = sass_make_compiler();
  static const char* const names[] = {
    "named color callback", "HSL color callback", "modern color callback",
    "wide-gamut color callback", "modern missing-channel callback",
    "legacy missing-channel callback", "P3 missing-channel callback",
    "alpha callback", "created color callback"
  };
  struct SassFunction* function;
  struct SassImport* input;
  test_case_begin(names[mode]);
  assert(compiler);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  function = sass_make_function("edit($value)", edit_color, &state);
  assert(function);
  sass_compiler_add_custom_function(compiler, function);
  input = test_content_import(source, "color-test.scss");
  assert(input);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  if (sass_compiler_get_status(compiler) != 0)
    fprintf(stderr, "%s\n", sass_error_get_string(sass_compiler_get_error(compiler)));
  assert(sass_compiler_get_status(compiler) == 0);
  assert(state.calls == 1);
  if (!strstr(sass_compiler_get_output_string(compiler), expected))
    fprintf(stderr, "Expected: %s\nActual: %s\n", expected, sass_compiler_get_output_string(compiler));
  assert(strstr(sass_compiler_get_output_string(compiler), expected));
  sass_delete_compiler(compiler);
  test_case_end();
}

int main(void)
{
  TEST_BEGIN();
  TEST_RUN(check_direct());
  TEST_RUN(check_cached_hash());
  check_callback(MODE_NAMED, "a { x: edit(red); }", "x: blue;");
  check_callback(MODE_HSL,
    "@use 'sass:color'; $v: edit(hsl(120, 100%, 50%));"
    "@if color.space($v) != hsl { @error 'space'; }"
    "a { x: color.channel($v, 'red', $space: rgb); }", "x: 255;");
  check_callback(MODE_MODERN,
    "@use 'sass:color'; $v: edit(color(srgb 0.1 0.2 0.3 / 0.5));"
    "@if color.space($v) != srgb { @error 'space'; }"
    "a { r: color.channel($v, 'red'); g: color.channel($v, 'green');"
    "b: color.channel($v, 'blue'); alpha: color.channel($v, 'alpha'); }",
    "r: 0.2;\n  g: 0.1;\n  b: 0.4;\n  alpha: 0.75;");
  check_callback(MODE_WIDE,
    "@use 'sass:color'; $v: edit(color(display-p3 1 0 0));"
    "@if color.space($v) != display-p3 { @error 'space'; }"
    "a { space: color.space($v); }", "space: display-p3;");
  check_callback(MODE_MODERN_MISSING,
    "@use 'sass:color'; $v: edit(color(srgb 0.1 none 0.3 / none));"
    "@if not color.is-missing($v, 'green') or not color.is-missing($v, 'alpha') { @error 'missing'; }"
    "a { r: color.channel($v, 'red'); }", "r: 0.2;");
  check_callback(MODE_P3_MISSING,
    "@use 'sass:color'; $v: edit(color(display-p3 0.1 none none / none));"
    "@if color.space($v) != display-p3 or not color.is-missing($v, 'green') or not color.is-missing($v, 'blue') or not color.is-missing($v, 'alpha') { @error 'missing'; }"
    "a { space: color.space($v); }", "space: display-p3;");
  check_callback(MODE_ALPHA, "a { x: edit(red); }", "x: rgba(255, 0, 0, 0.5);");
  check_callback(MODE_MISSING,
    "@use 'sass:color'; $v: edit(rgb(none 30 none / none));"
    "@if not color.is-missing($v, 'blue') or not color.is-missing($v, 'alpha') { @error 'missing'; }"
    "a { r: color.channel($v, 'red'); g: color.channel($v, 'green'); }",
    "r: 10;\n  g: 30;");
  check_callback(MODE_CREATED, "a { x: edit(red); }", "x: rgba(10, 20, 30, 0.5);");
  return TEST_END();
}
