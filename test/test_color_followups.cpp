#include "content_helpers.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <sass.h>

static std::string compile(const char* source, const char* path,
  SassOutputStyle output_style = SASS_STYLE_EXPANDED, int precision = -1)
{
  SassCompiler* compiler = sass_make_compiler();
  SassImport* input = test_content_import(source, path);
  TEST_REQUIRE(compiler != NULL && input != NULL, "compiler and input allocated");
  if (precision >= 0) sass_compiler_set_precision(compiler, precision);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_logger_colors(compiler, false);
  sass_compiler_set_logger_unicode(compiler, false);
  sass_compiler_set_output_style(compiler, output_style);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  if (!sass_compiler_get_status(compiler)) sass_compiler_compile(compiler);
  if (!sass_compiler_get_status(compiler)) sass_compiler_render(compiler);
  if (sass_compiler_get_status(compiler)) {
    const char* message = sass_error_get_string(sass_compiler_get_error(compiler));
    fprintf(stderr, "%s\n", message);
    TEST_REQUIRE(false, message);
  }
  std::string output(sass_compiler_get_output_string(compiler));
  sass_delete_compiler(compiler);
  return output;
}

static void expect(const std::string& output, const char* expected)
{
  if (output.find(expected) == std::string::npos)
    fprintf(stderr, "Expected output to contain: %s\nActual output:\n%s\n",
      expected, output.c_str());
  TEST_REQUIRE(output.find(expected) != std::string::npos, expected);
}

static std::string compile_error(const std::string& source)
{
  SassCompiler* compiler = sass_make_compiler();
  SassImport* input = test_content_import(source.c_str(), "color-error.scss");
  TEST_REQUIRE(compiler != NULL && input != NULL, "compiler and input allocated");
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  if (!sass_compiler_get_status(compiler)) sass_compiler_compile(compiler);
  TEST_REQUIRE(sass_compiler_get_status(compiler) != 0, "expected compilation error");
  std::string error(sass_error_get_string(sass_compiler_get_error(compiler)));
  sass_delete_compiler(compiler);
  return error;
}

int main()
{
  TEST_BEGIN();
  const char* source =
    "@use \"sass:color\";\n"
    ".colors {\n"
    "  negative-change: color.change(lch(50% 20 30deg), $chroma: -10);\n"
    "  negative-adjust: color.adjust(lch(50% 20 30deg), $chroma: -30);\n"
    "  negative-scale: color.scale(lch(50% 20 30deg), $chroma: -100%);\n"
    "  lab-missing: color.change(lab(50% 20 none), $lightness: 110%);\n"
    "  lch-missing-chroma: color.change(lch(50% none 30deg), $lightness: 110%);\n"
    "  lch-missing-hue: color.change(lch(50% 20 none), $lightness: 110%);\n"
    "  lch-alpha: color.change(lch(50% none 30deg / 0.5), $lightness: 110%);\n"
    "  lch-in-range: lch(50% none 30deg);\n"
    "  lch-full: color.change(lch(50% 20 30deg), $lightness: 110%);\n"
    "  oklab-control: color.change(oklab(0.5 0.1 none), $lightness: 1.1);\n"
    "  oklch-control: color.change(oklch(0.5 0.2 none), $lightness: 1.1);\n"
    "}\n";
  std::string output;
  TEST_CASE("color change adjust and scale preserve negative chroma behavior", [&] {
    output = compile(source, "color-followups.scss");
    expect(output, "negative-change: lch(50% 10 210deg);");
    expect(output, "negative-adjust: lch(50% 0 30deg);");
    expect(output, "negative-scale: lch(50% 0 30deg);");
  });
  TEST_CASE("missing color components and alpha survive changes", [&] {
    expect(output, "lab-missing: lab(from black 110% 20 none);");
    expect(output, "lch-missing-chroma: lch(from black 110% none 30deg);");
    expect(output, "lch-missing-hue: lch(from black 110% 20 none);");
    expect(output, "lch-alpha: lch(from black 110% none 30deg / 0.5);");
    expect(output, "lch-in-range: lch(50% none 30deg);");
    expect(output, "lch-full: color-mix(in lch,");
    expect(output, "oklab-control: oklab(110% 0.1 none);");
    expect(output, "oklch-control: oklch(110% 0.2 none);");
  });
  TEST_CASE("changed missing-component colors round-trip through CSS", [&] {
    std::string roundtrip = compile(output.c_str(), "color-followups.css");
    expect(roundtrip, "lab(from black 110% 20 none)");
    expect(roundtrip, "lch(from black 110% none 30deg)");
    expect(roundtrip, "lch(from black 110% 20 none)");
  });
  TEST_CASE("compressed color output retains missing components", [&] {
    std::string compressed = compile(source, "color-followups.scss",
      SASS_STYLE_COMPRESSED);
    expect(compressed, "lab(from red 110 20 none)");
    expect(compressed, "lch(from red 110 none 30)");
  });
#if defined(_WIN32) && (defined(_M_X64) || defined(__x86_64__))
  TEST_CASE("extreme LCH colors retain exact Windows x64 serialization", [&] {
    const std::string css = compile(
      "@use \"sass:color\"; a {"
      " p3: color.to-space(color(display-p3 -999999 0 0), lch);"
      " xyz: color.to-space(color(xyz -999999 0 0), lch); }",
      "extreme-lch.scss", SASS_STYLE_EXPANDED, 10);
    const std::string expected =
      "a {\n"
      "  p3: color-mix(in lch, color(xyz -107482896009634.61 -50580183886727.57 -376620475.52490234) 100%, black);\n"
      "  xyz: color-mix(in lch, color(xyz -999998.9999993658 0.000000211 0.0000133413) 100%, black);\n"
      "}\n";
    TEST_REQUIRE(css == expected, "complete extreme LCH serialization");
  });
#endif
  TEST_CASE("rectangular interpolation errors use normalized hue methods", [&] {
    const char* methods[] = {"shorter", "LONGER", "increasing", "decreasing"};
    const char* normalized[] = {"shorter", "longer", "increasing", "decreasing"};
    for (size_t i = 0; i < 4; ++i) {
      std::string input = "@use \"sass:color\"; a {b: color.mix(red, blue, $method: srgb ";
      input += methods[i];
      input += " hue)}";
      std::string expected = "$method: Hue interpolation method \"HueInterpolationMethod.";
      expected += normalized[i];
      expected += " hue\" may not be set for rectangular color space srgb.";
      expect(compile_error(input), expected.c_str());
    }
  });
  return TEST_END();
}
