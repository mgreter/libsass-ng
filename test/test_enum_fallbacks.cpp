#include "../src/col_spaces.hpp"
#include <sass.h>

#include <cassert>
#include <cstring>
#include <stdexcept>

static void expect_no_matrix(const Sass::ColorSpace& source, const Sass::ColorSpace& dest)
{
  bool threw = false;
  try {
    source.transformationMatrix(dest);
  } catch (const std::runtime_error& error) {
    threw = std::strcmp(error.what(), "transformation-matrix not implemented") == 0;
  }
  assert(threw);
}

int main()
{
  using namespace Sass;
  const ColorSpace* sources[] = {
    &ColorSpaces::a98rgb, &ColorSpaces::displayP3, &ColorSpaces::displayP3Linear,
    &ColorSpaces::lms, &ColorSpaces::protophotoRgb, &ColorSpaces::rec2020,
    &ColorSpaces::srgb, &ColorSpaces::srgb_linear, &ColorSpaces::xyzd50,
    &ColorSpaces::xyzd65
  };
  const ColorSpace* unsupported[] = {
    &ColorSpaces::hsl, &ColorSpaces::hwb, &ColorSpaces::lab,
    &ColorSpaces::lch, &ColorSpaces::oklab, &ColorSpaces::oklch
  };
  TEST_BEGIN();
  TEST_CASE("unsupported color-space matrix fallbacks", [&] {
    for (const ColorSpace* source : sources) {
      for (const ColorSpace* dest : unsupported)
        expect_no_matrix(*source, *dest);
      expect_no_matrix(*source, *source);
    }
    expect_no_matrix(ColorSpaces::displayP3, ColorSpaces::displayP3Linear);
    expect_no_matrix(ColorSpaces::displayP3Linear, ColorSpaces::displayP3);
    const ColorSpace* srgb_sources[] = {&ColorSpaces::srgb, &ColorSpaces::srgb_linear};
    for (const ColorSpace* source : srgb_sources) {
      expect_no_matrix(*source, ColorSpaces::rgb);
      expect_no_matrix(*source, ColorSpaces::srgb);
      expect_no_matrix(*source, ColorSpaces::srgb_linear);
    }
  });
  TEST_CASE("supported color-space matrix lookup", [&] {
    assert(ColorSpaces::a98rgb.transformationMatrix(ColorSpaces::srgb) == ColorSpaces::linearA98RgbToLinearSrgb);
    assert(ColorSpaces::srgb.transformationMatrix(ColorSpaces::xyzd50) == ColorSpaces::linearSrgbToXyzD50);
    assert(ColorSpaces::xyzd65.transformationMatrix(ColorSpaces::lms) == ColorSpaces::xyzD65ToLms);
  });
  TEST_CASE("unsupported and supported Sass value operations", [] {
    SassValue* lhs = sass_make_number(1, "");
    SassValue* rhs = sass_make_number(2, "");
    const SassOperator unsupported_ops[] = { ASSIGN, IESEQ, static_cast<SassOperator>(15) };
    for (SassOperator op : unsupported_ops) {
      SassValue* result = sass_value_op(op, lhs, rhs);
      assert(sass_value_is_error(result));
      assert(std::strstr(sass_error_get_message(result), "Operation not implemented."));
      sass_delete_value(result);
    }
    SassValue* result = sass_value_op(ADD, lhs, rhs);
    assert(sass_value_is_number(result));
    assert(sass_number_get_value(result) == 3);
    sass_delete_value(result);
    sass_delete_value(lhs);
    sass_delete_value(rhs);
  });
  return TEST_END();
}
