#include "content_helpers.h"
#include "../src/calc_names.hpp"
#include "../src/compiler.hpp"
#include "../src/fn_colors.hpp"
#include "../src/fn_maps.hpp"
#include "../src/ast_colors.hpp"
#include <sass.h>

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

static long allocation_countdown = -1;
static size_t counted_allocations = 0;
static size_t injected_failures = 0;

void* operator new(std::size_t size)
{
  if (allocation_countdown >= 0) {
    ++counted_allocations;
    if (allocation_countdown-- == 0) {
      allocation_countdown = -1;
      ++injected_failures;
      throw std::bad_alloc();
    }
  }
  if (void* memory = std::malloc(size ? size : 1)) return memory;
  throw std::bad_alloc();
}

void operator delete(void* memory) noexcept { std::free(memory); }
void* operator new[](std::size_t size) { return ::operator new(size); }
void operator delete[](void* memory) noexcept { ::operator delete(memory); }
#if __cplusplus >= 201402L
void operator delete(void* memory, std::size_t) noexcept { std::free(memory); }
void operator delete[](void* memory, std::size_t) noexcept { std::free(memory); }
#endif

static void check_registration_failures(void (*register_functions)(Sass::Compiler&))
{
  size_t allocation_total;
  {
    Sass::Compiler compiler;
    counted_allocations = 0;
    allocation_countdown = 1000000;
    register_functions(compiler);
    allocation_countdown = -1;
    allocation_total = counted_allocations;
  }
  assert(allocation_total > 0 && allocation_total < 1000000);
  const size_t failures_before = injected_failures;
  size_t caught_failures = 0;
  // Each partial registration is destroyed before trying a fresh compiler.
  for (size_t index = 0; index < allocation_total; ++index) {
    Sass::Compiler compiler;
    allocation_countdown = static_cast<long>(index);
    try {
      register_functions(compiler);
    } catch (const std::bad_alloc&) {
      ++caught_failures;
    }
    allocation_countdown = -1;
  }
  assert(injected_failures > failures_before);
  assert(caught_failures == injected_failures - failures_before);
  Sass::Compiler recovered;
  register_functions(recovered);
}

static void check_missing_channel_translation()
{
  using namespace Sass;
  SourceSpan span;
  ColorObj lab = ColorSpaces::xyzd50.translate(ColorSpaces::lab,
    span, 0.2, 0.2, 0.2, 0.5, false, true, true, false, false);
  assert(lab->space() == ColorSpaces::lab);
  assert(std::isfinite(lab->getChannel0()));
  assert(!lab->getChannel1OrNull() && !lab->getChannel2OrNull());
  assert(lab->getAlpha() == 0.5);
  ColorObj oklab = ColorSpaces::lms.translate(ColorSpaces::oklab,
    span, 0.125, 0.125, 0.125, 0.25, false, true, true, false, false);
  assert(oklab->space() == ColorSpaces::oklab);
  assert(std::abs(oklab->getChannel0() - 0.5) < 1e-8);
  assert(!oklab->getChannel1OrNull() && !oklab->getChannel2OrNull());
  assert(oklab->getAlpha() == 0.25);
}

static void check(const char* source, const char* expected, bool error = false)
{
  SassCompiler* compiler = sass_make_compiler();
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  sass_compiler_set_suppress_stderr(compiler, true);
  SassImport* input = test_content_import(source, "builtin-reachability.scss");
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  if (!sass_compiler_get_status(compiler)) sass_compiler_compile(compiler);
  if (!sass_compiler_get_status(compiler)) sass_compiler_render(compiler);
  const char* actual = error
    ? sass_error_get_string(sass_compiler_get_error(compiler))
    : sass_compiler_get_output_string(compiler);
  const bool matched = (sass_compiler_get_status(compiler) != 0) == error &&
    actual && std::strcmp(actual, expected) == 0;
  if (!matched) {
    std::fprintf(stderr, "Source: %s\nExpected: %s\nActual: %s\nError: %s\n",
      source, expected, actual ? actual : "(null)",
      sass_compiler_get_status(compiler)
        ? sass_error_get_string(sass_compiler_get_error(compiler)) : "(none)");
  }
  assert(matched);
  sass_delete_compiler(compiler);
}

int main()
{
  using namespace Sass;
  TEST_BEGIN();
  TEST_CASE("unknown rounding modes map to OTHER", [&] {
    assert(Round::Parse("no") == Round::OTHER);
    assert(Round::Parse("nope") == Round::OTHER);
  });
  TEST_RUN(check("@use 'sass:selector'; a {x: selector.append('.a', null)}",
    "null is not a valid selector: it must be a string,\n"
    "a list of strings, or a list of lists of strings.", true));
  TEST_RUN(check("@use 'sass:selector'; a {x: selector.append('.a', '*')}",
    "Can't append * to .a.", true));
  TEST_RUN(check("@use 'sass:selector'; a {x: selector.append('.a', '>')}",
    "Can't append > to .a.", true));
  TEST_RUN(check("a {x: quote(red);}", "a {\n  x: \"red\";\n}\n"));
  TEST_RUN(check("@use 'sass:color'; a {x: color.mix(red, blue, $method: hsl shorter hue extra)}",
    "$method: Expected nothing after \"hue\" in (hsl shorter hue extra).", true));
  TEST_RUN(check("a {x: round(nearest, var(--number), 2px); y: round(up, 2px, var(--step));}",
    "a {\n  x: round(nearest, var(--number), 2px);\n  y: round(up, 2px, var(--step));\n}\n"));
  TEST_RUN(check("@use 'sass:map'; @use 'sass:meta';"
    "$map: (a: 1, b: 2, c: 3); $map: map.remove($map, a, c);"
    "a {x: meta.inspect($map); y: meta.inspect(map.deep-merge((a: (x: 1), b: 2), (a: (y: 3), c: 4)));}",
    "a {\n  x: (b: 2);\n  y: (a: (x: 1, y: 3), b: 2, c: 4);\n}\n"));
  TEST_RUN(check("@use 'sass:color'; a {"
    "x: color.to-space(lch(50% none none), lab);"
    "y: color.to-space(oklch(50% none none), oklab);}",
    "a {\n  x: lab(50% none none);\n  y: oklab(50% none none);\n}\n"));
  TEST_RUN(check("@use 'sass:meta'; a {x: meta.calc-args(round(nearest, foo, 2px));}",
    "a {\n  x: nearest foo 2px;\n}\n"));
  TEST_RUN(check("a {x: round(foo, 2px, 1px);}",
    "a {\n  x: round(foo, 2px, 1px);\n}\n"));
  TEST_RUN(check("a {x: round(1px, 2px, 3px);}",
    "1px must be either nearest, up, down or to-zero.", true));
  TEST_RUN(check("a {x: hsla(1, 2);}", "Missing argument $lightness.", true));
  TEST_RUN(check_missing_channel_translation());
  TEST_RUN(check_registration_failures(Functions::Colors::registerFunctions));
  TEST_RUN(check_registration_failures(Functions::Maps::registerFunctions));
  TEST_RUN(check("a {x: rgb(1, 2, 3);}", "a {\n  x: rgb(1, 2, 3);\n}\n"));
  return TEST_END();
}
