/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#ifndef SASS_LOGGER_HPP
#define SASS_LOGGER_HPP

// sass.hpp must go before all system headers
// to get the __EXTENSIONS__ fix on Solaris.
#include "capi_sass.hpp"

#include <bitset>
#include <sstream>
#include "strings.hpp"
#include "constants.hpp"
#include "backtrace.hpp"
#include "callstack.hpp"
#include "terminal.hpp"

namespace Sass {

  void print_wrapped(sass::string const& input, size_t width, sass::ostream& os);

  // The logger belongs to context
  class Logger : public OutputOptions {

  public:

    // sass::string PWD = get_pwd();

    enum WarningType : uint8_t {
      WARN_MATH_DIV,
      WARN_CAPI_FN,
      WARN_ANGLE_CONVERT,
      WARN_NUMBER_ARG,
      WARN_NUMBER_PERCENT,
      WARN_GLOBAL_ASSIGN,
      WARN_GLOBAL_ASSIGN_ROOT,
      WARN_COLOR_ITPL,
      WARN_EMPTY_SELECTOR,
      WARN_DOUBLE_PARENT,
      WARN_STRING_CALL,
      WARN_MOZ_DOC,
      WARN_RULE,
      WARN_SEL_USELESS,
      WARN_SEL_USELESS_EXTEND,
      WARN_SEL_ERROR,
      WARN_SEL_BOGUS,
      WARN_ELSEIF,
      WARN_FN_UNITS,
      WARN_DUPE_VAR_FLAG,
      WARN_DOUBLE_DASH_MIXIN,
      WARN_ABS_PERCENT,
      WARN_MS_ALPHA,
      WARN_FUNCTION_NAME,
      WARN_IF_FUNCTION,
      WARN_ADJACENT_COMPOUNDS,
      WARN_COLOR_OPACITY,
      WARN_WITH_PRIVATE,
      WARN_FEATURE_EXISTS,
      WARN_MISPLACED_REST,
      DEPR_COLOR_FUNCTIONS,
      DEPR_GLOBAL_BUILTIN,
      WARN_STRICT_UNARY,
      WARNING_TYPE_COUNT,
    };

    // Epsilon for precision
    // double epsilon;

    // warning buffers
    sass::ostream logstrm;

    // The current callstack
    BackTraces callStack;

    // Current executed function
    FunctionExpression* fn;

    // Available columns on tty
    size_t columns;

    // Flags for unicode and color
    bool support_colors = false;
    bool support_unicode = false;

    // Helper function to ease color output. Returns the
    // passed color if color output is enable, otherwise
    // it will simply return an empty string.
    inline const char* getTerm(const char* color) const {
      if (support_colors) {
        return color;
      }
      return Constants::String::empty;
    }

    // Remember which warnings have already reported.
    // Only report them once and just write an additional
    // line reporting how many additional warnings are waiting
    std::bitset<WARNING_TYPE_COUNT> reported;

    // How many warnings have been suppressed
    int suppressed = 0;

  private:

    // Split the line to three parts for error reporting.
    // The `lhs_len` is the position where the error reporting
    // should start and `mid_len` how many characters should be
    // highlighted. It will fill the strings `lhs`, `mid` and `rhs`
    // accordingly so the total length is not bigger than `columns`.
    // Strings might be shortened and ellipsis are added as needed.
    void splitLine(
      sass::string line,
      size_t lhs_len,
      size_t mid_len,
      size_t columns,
      sass::string& lhs,
      sass::string& mid,
      sass::string& rhs) const;

  private:

    // Write warning header to error stream
    void writeWarnHead(
      bool deprecation = false,
      WarningType type = WARN_CAPI_FN);

    static const char* deprecationId(
      WarningType type);

    // Print to stderr stream
    void printWarning(
      const sass::string& message,
      const SourceSpan& pstate,
      WarningType type,
      bool deprecation = false);

    // Helper for `printWarning` (with the frame already on the stack)
    void printWarningInFrame(
      const sass::string& message,
      const SourceSpan& pstate,
      WarningType type,
      bool deprecation);

  public:

    bool hasReportedWarning(
      WarningType type) const;

  private:

    // Format and print source-span
    void printSourceSpan(
      const SourceSpan& pstate,
      sass::ostream& stream,
      bool unicode = false);

  public:

    // Print `amount` of `traces` to output stream `os`.
    // Each trace must have a source; use SourceSpan::internal32 for internal frames.
    void writeStackTraces(sass::ostream& os,
													const StackTraces& traces,
													const sass::string& indent = "  ",
													bool showPos = true,
													size_t showTraces = sass::string::npos);

  public:

    // Default constructor
    Logger(bool colors = false, bool unicode = false,
      int precision = SassDefaultPrecision,
      size_t columns = SassDefaultColumns,
      SassOutputStyle style = SASS_STYLE_NESTED);
    // The log stream is owned and cannot be copied.
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;
    Logger(Logger&&) = default;
    Logger& operator=(Logger&&) = default;

    // Auto-detect if colors and unicode is supported
    // Mostly depending if a terminal is connected
    // Additionally fetches available terminal columns
    void autodetectCapabalities();

    // Enable terminal ANSI color support
    void setLogColors(bool enable);
    // Enable terminal unicode support
    void setLogUnicode(bool enable);
    // Set available columns to break debug text
    void setLogColumns(size_t columns = NPOS);

    // Precision for numbers to be printed
    // void setPrecision(int precision);

    // Print a debug message with a source-backed span (used by @debug).
    void addDebug(const sass::string& message, const SourceSpan& pstate);

    // Print a warning without any SourceSpan (used by @warn)
    void addWarning(const sass::string& message, WarningType);

    // Spans passed to warnings and deprecations must have a source.
    // Print a warning with SourceSpan attached (used internally)
    // Postpone the actual message creation to save performance
    // Repeated deprecations will get swallowed by default
    void addWarning(const SourceSpan& pstate,
      WarningType type, std::function<sass::string()> message)
    {
      if (reported[type]) {
        if (type != WARN_RULE) {
          suppressed += 1;
          return;
        }
      }
      printWarning(message(), pstate, type, false);
      reported[type] = true;
    }

    // Repeated deprecations will get swallowed by default
    // Postpone the actual message creation to save performance
    // Can be a big chunk of execution time for old code bases
    // E.g. old bolt-bench test-suite improves by 15% that way
    void addDeprecation(const SourceSpan& pstate, WarningType type,
      std::function<sass::string()> message)
    {
      if (reported[type]) {
        if (type != WARN_RULE) {
          suppressed += 1;
          return;
        }
      }
      printWarning(message(), pstate, type, true);
      reported[type] = true;
    }

    // Deprecation for a global built-in function that is also available
    // as `replacement` in a built-in module, like dart-sass does
    // (`warnForGlobalBuiltIn`), e.g. `percentage()` -> `math.percentage`.
    void warnForGlobalBuiltIn(const SourceSpan& pstate,
      const sass::string& replacement)
    {
      addDeprecation(pstate, DEPR_GLOBAL_BUILTIN, [&replacement]() {
        return "Global built-in functions are deprecated and will be "
          "removed in LibSass 5.0.0.\nUse " + replacement + " instead.\n\n"
          "More info and automated migrator: https://sass-lang.com/d/import";
      });
    }

  public:

    // Implicitly allow conversion
    operator BackTraces&() {
      return callStack; }

  };

}

#endif
