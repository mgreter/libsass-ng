#include "../src/capi_sass.hpp"
#include "content_helpers.h"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

static std::uint64_t bits(double value)
{
  std::uint64_t result;
  std::memcpy(&result, &value, sizeof result);
  return result;
}

int main()
{
  TEST_BEGIN();
#if (defined(__MINGW32__) && defined(_UCRT)) || defined(_MSC_VER)
  TEST_CASE("platform trigonometric reference bits", [] {
    assert(bits(sass::sin(-5589671069.75615)) == UINT64_C(0xbfae651bfff5b8a7));
    assert(bits(sass::cos(-5589671069.75615)) == UINT64_C(0x3feff18d530a781a));
    assert(bits(sass::atan2(0.10402144584804773, 0.5157082695513964)) == UINT64_C(0x3fc979fde41ee0f4));
  });
  TEST_CASE("Windows atan2 Sass and calculation output", [] {
    const char* source =
      "@use 'sass:math'; a {"
      "math-atan2: math.atan2(0.10402144584804773, 0.5157082695513964) * 10000000000000000;"
      "calc-atan2: calc(atan2(0.10402144584804773, 0.5157082695513964) * 10000000000000000); }";
    SassCompiler* compiler = sass_make_compiler();
    assert(compiler);
    sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
    sass_compiler_set_precision(compiler, 10);
    sass_compiler_set_suppress_stderr(compiler, true);
    SassImport* input = test_content_import(source, "trig.scss");
    assert(input);
    sass_compiler_set_entry_point(compiler, input);
    sass_delete_import(input);
    sass_compiler_parse(compiler);
    assert(!sass_compiler_get_status(compiler));
    sass_compiler_compile(compiler);
    assert(!sass_compiler_get_status(compiler));
    sass_compiler_render(compiler);
    assert(!sass_compiler_get_status(compiler));
    const char* output = sass_compiler_get_output_string(compiler);
    assert(output);
    assert(std::strcmp(output,
      "a {\n  math-atan2: 114038880000946432deg;\n"
      "  calc-atan2: 114038880000946432deg;\n}\n") == 0);
    sass_delete_compiler(compiler);
  });
#else
  TEST_CASE_SKIP("platform trigonometric reference bits", [] {});
  TEST_CASE_SKIP("Windows atan2 Sass and calculation output", [] {});
#endif
  TEST_CASE("trigonometric signed-zero and non-finite behavior", [] {
    assert(std::signbit(sass::sin(-0.0)));
    assert(sass::cos(-0.0) == 1.0);
    assert(std::signbit(sass::atan2(-0.0, 1.0)));
    assert(sass::atan2(0.0, -1.0) > 3.0);
    assert(sass::atan2(-0.0, -1.0) < -3.0);
    assert(std::isnan(sass::sin(std::numeric_limits<double>::infinity())));
    assert(std::isnan(sass::cos(std::numeric_limits<double>::infinity())));
    assert(std::isnan(sass::atan2(std::numeric_limits<double>::quiet_NaN(), 1.0)));
  });
  return TEST_END();
}
