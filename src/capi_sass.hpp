/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#ifndef SASS_CAPI_SASS_HPP
#define SASS_CAPI_SASS_HPP

// This include must be the first in all compile units!
// Otherwise you may run into issues with other headers!

// #define DEBUG_SHARED_PTR

// Undefine extensions macro to tell sys includes
// that we do not want any macros to be exported
// mainly fixes an issue on SmartOS (SEC macro)
#undef __EXTENSIONS__

#ifdef _MSC_VER
#pragma warning(disable : 26812)
#endif

// applies to MSVC and MinGW
#ifdef _WIN32
// we do not want the ERROR macro
# ifndef NOGDI
#  define NOGDI
# endif
// we do not want the min/max macro
# ifndef NOMINMAX
#  define NOMINMAX
# endif
// we do not want the IN/OUT macro
# ifndef _NO_W32_PSEUDO_MODIFIERS
#  define _NO_W32_PSEUDO_MODIFIERS
# endif
#endif

// should we be case insensitive
// when dealing with files or paths
#ifndef FS_CASE_SENSITIVITY
# ifdef _WIN32
#  define FS_CASE_SENSITIVITY 0
# else
#  define FS_CASE_SENSITIVITY 1
# endif
#endif

// path separation char
#ifndef PATH_SEP
# ifdef _WIN32
#  define PATH_SEP ';'
# else
#  define PATH_SEP ':'
# endif
#endif

// OS specific line feed
// since std::endl flushes
#ifndef STRMLF
# ifdef _WIN32
#  define STRMLF '\n'
# else
#  define STRMLF '\n'
# endif
#endif

// ToDo: remove before release
#define _CRT_SECURE_NO_WARNINGS

#include <cmath>
#include <cassert>
#include <stdexcept>

// Include C-API headers
#include "sass/base.h"
#include "sass/version.h"

// Include allocator
#include "memory.hpp"

// Include random seed
#include "randomize.hpp"

// Small helper to avoid typing
#define NPOS std::string::npos

#if defined(__MINGW32__) && defined(_UCRT)
extern "C" __declspec(dllimport) double __cdecl sass_ucrt_pow(double, double) __MINGW_ASM_CRT_CALL(pow);
extern "C" __declspec(dllimport) double __cdecl sass_ucrt_sin(double) __MINGW_ASM_CRT_CALL(sin);
extern "C" __declspec(dllimport) double __cdecl sass_ucrt_cos(double) __MINGW_ASM_CRT_CALL(cos);
extern "C" __declspec(dllimport) double __cdecl sass_ucrt_atan2(double, double) __MINGW_ASM_CRT_CALL(atan2);
#endif

namespace sass {

  // Bypass libmingwex to match the Dart VM's Windows trigonometry.
  inline double sin(double value)
  {
#if defined(__MINGW32__) && defined(_UCRT)
    return sass_ucrt_sin(value);
#else
    return std::sin(value);
#endif
  }

  inline double cos(double value)
  {
#if defined(__MINGW32__) && defined(_UCRT)
    return sass_ucrt_cos(value);
#else
    return std::cos(value);
#endif
  }

  inline double atan2(double y, double x)
  {
#if defined(__MINGW32__) && defined(_UCRT)
    return sass_ucrt_atan2(y, x);
#else
    return std::atan2(y, x);
#endif
  }

  // Round half away from zero like `std::round`, but also correct for
  // the largest double below 0.5 (0.49999999999999994), which MinGW-w64
  // rounds to 1, apparently as `floor(x + 0.5)`. Dart's `round()` gives 0.
  // Both `trunc` and `value - trunc(value)` are exact for all doubles.
  inline double round(double value)
  {
    double truncated = std::trunc(value);
    if (std::fabs(value - truncated) >= 0.5) {
      truncated += std::copysign(1.0, value);
    }
    // Like dart-sass (which rounds to an int), never return
    // negative zero (adding positive zero turns -0 into +0).
    return truncated + 0.0;
  }

  // Like `math.pow` of the Dart VM (dart-sass), which handles a few
  // exponents itself (see `InvokeDoublePow`) and uses the C library
  // `pow` for the rest. So `pow(x, 3)` is `x * x * x`, which is not
  // always the correctly rounded result, e.g. for color conversions.
  inline double pow(double base, double exponent)
  {
    if (exponent == 0.0) return 1.0;
    if (exponent == 1.0) return base;
    if (exponent == 2.0) return base * base;
    if (exponent == 3.0) return base * base * base;
    if (base == 1.0) return 1.0;
    if (std::isnan(base) || std::isnan(exponent)) return NAN;
    if (base != -INFINITY && exponent == 0.5) {
      if (base == 0.0) return 0.0;
      return std::sqrt(base);
    }
#if defined(__MINGW32__) && defined(_UCRT)
    // Bypass libmingwex: UCRT matches the Dart VM's Windows pow more closely.
    return sass_ucrt_pow(base, exponent);
#elif defined(__MINGW32__)
    // The `pow` of MinGW-w64 (libmingwex, also used with UCRT) is often
    // off by one ulp, e.g. for about half of all integer exponents, so
    // `math.pow(0.000000000001, -2)` gave `1000000000000000100000000`.
    // Computing it with 80-bit `powl` and rounding to double is correct
    // in all but rare double rounding cases, like the accurate `pow` of
    // other C libraries (MSVC, glibc, Apple) used by the Dart VM.
    return static_cast<double>(::powl(
      static_cast<long double>(base),
      static_cast<long double>(exponent)));
#else
    return std::pow(base, exponent);
#endif
  }

}

// output behaviors
namespace Sass {

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  const double PI = std::acos(-1);

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  extern sass::string get_pwd();

  // sass inspect options
  class InspectOptions
  {
  public:

    // Change default input syntax for entry point
    // Only applied if entry point has AUTO syntax
    SassImportSyntax input_syntax;

    // Output style for the generated CSS code
    // A value from above SASS_STYLE_* constants
    SassOutputStyle output_style;

    // Precision for fractional numbers
    int precision;

    // Epsilon for fuzzy compare
    double epsilon;

    // Number format for sprintf.
    // Cached to speed up output.
    char nr_sprintf[32];

    // Update precision and epsilon etc.
    void setPrecision(int newPrecision)
    {
      // Clamp to a sane range: negative values would create an invalid
      // format string, and huge ones would not fit the output buffer.
      if (newPrecision < 0) newPrecision = 0;
      if (newPrecision > SassMaxPrecision) newPrecision = SassMaxPrecision;
      this->precision = newPrecision;
      this->epsilon = std::pow(0.1, newPrecision);
      // Update sprintf format to match precision
      snprintf(this->nr_sprintf, 32, "%%.%df", newPrecision);
    }

    // initialization list (constructor with defaults)
    InspectOptions(
      SassOutputStyle style = SASS_STYLE_NESTED,
      int precision = SassDefaultPrecision) :
      input_syntax(SASS_IMPORT_AUTO),
      output_style(style),
      precision(precision)
    {
      setPrecision(precision);
      // Update sprintf format to match precision
      // snprintf(nr_sprintf, 32, "%%.%df", precision);
      // epsilon = pow(0.1, precision);
    }

  };
  // EO class InspectOptions

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // sass source-map options
  class SrcMapOptions
  {
  public:

    // Case 1: create no source-maps
    // Case 2: create source-maps, but no reference in css
    // Case 3: create source-maps, reference to file in css
    // Case 4: create source-maps, embed the json in the css
    // Note: Writing source-maps to disk depends on implementor
    SassSrcMapMode mode;

    // Flag to embed full sources
    // Ignored for SASS_SRCMAP_NONE
    bool embed_contents;

    // create file URLs for sources
    bool file_urls;

    // Flags to enable more details
    bool enable_openers;
    bool enable_closers;

    // Directly inserted in source maps
    sass::string root;

    // Path where source map is saved
    sass::string path;

    // Path to file that loads us
    sass::string origin;

    // Init everything to false
    SrcMapOptions() :
      mode(SASS_SRCMAP_NONE),
      embed_contents(false),
      file_urls(false),
      enable_openers(false),
      enable_closers(false)
    {}

  };
  // EO class SrcMapOptions

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // sass output and inspect options
  class OutputOptions : public InspectOptions
  {
  public:
    // String to be used for indentation
    const char* indent;
    // String to be used to for line feeds
    const char* linefeed;

    // Emit comments in the generated CSS indicating
    // the corresponding source line.
    bool source_comments;

    // Enable to not print anything on stderr (quiet mode)
    bool suppress_stderr = false;

    // Sourcemap related options
    SrcMapOptions mapopt;

    sass::string PWD = ".";

    // initialization list (constructor with defaults)
    OutputOptions(const InspectOptions& opt,
      const char* indent = "  ",
      const char* linefeed = "\n",
      bool source_comments = false) :
      InspectOptions(opt),
      indent(indent), linefeed(linefeed),
      source_comments(source_comments)
    { }

    // initialization list (constructor with defaults)
    OutputOptions(SassOutputStyle style = SASS_STYLE_NESTED,
      int precision = SassDefaultPrecision,
      const char* indent = "  ",
      const char* linefeed = "\n",
      bool source_comments = false) :
      InspectOptions(style, precision),
      indent(indent), linefeed(linefeed),
      source_comments(source_comments)
    { }

  };
  // EO class OutputOptions

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // helper to aid dreaded MSVC debug mode
  // see implementation for more details
  inline char* sass_copy_string(const sass::string& str) {
    // In MSVC the following can lead to segfault:
    // sass_copy_c_string(stream.str().c_str());
    // Reason is that the string returned by str() is disposed before
    // sass_copy_c_string is invoked. The string is actually a stack
    // object, so indeed nobody is holding on to it. So it seems
    // perfectly fair to release it right away. So the const char*
    // by c_str will point to invalid memory. I'm not sure if this is
    // the behavior for all compiler, but I'm pretty sure we would
    // have gotten more issues reported if that would be the case.
    // Wrapping it in a functions seems the cleanest approach as the
    // function must hold on to the stack variable until it's done.
    return sass_copy_c_string(str.c_str());
  }
  // EO sass_copy_string

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

};

/////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////

#ifdef NDEBUG
#define SASS_ASSERT(cond, msg) ((void)0)
#else
#ifdef DEBUG
#define SASS_ASSERT(cond, msg) assert(cond && msg)
#else
#define SASS_ASSERT(cond, msg) ((void)0)
#endif
#endif

/////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////

#endif
