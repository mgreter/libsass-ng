/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#include "logger.hpp"

#include <iomanip>
#include "file.hpp"
#include "source.hpp"
#include "character.hpp"
#include "utf8/checked.h"
#include "unicode.hpp"
#include "string_utils.hpp"

namespace Sass {

  // Default constructor
  Logger::Logger(bool colors, bool unicode, int precision, size_t columns, SassOutputStyle style) :
    OutputOptions(style, precision),
    // epsilon(std::pow(0.1, precision + 1)),
    columns(columns),
    support_colors(colors),
    support_unicode(unicode),
    reported(0),
    suppressed(0)
  {
    // Only required here (5%)
    PWD = get_pwd();
  }

  // Auto-detect if colors and unicode is supported
  // Mostly depending if a terminal is connected
  // Additionally fetches available terminal columns
  void Logger::autodetectCapabalities()
  {
    setLogColors(Terminal::hasColorSupport(true));
    setLogUnicode(Terminal::hasUnicodeSupport(true));
    const short detectedColumns = Terminal::getColumns(true);
    setLogColumns(detectedColumns > 0 ? static_cast<size_t>(detectedColumns) : 40);
  }
  // EO autodetectCapabalities

  // Enable terminal ANSI color support
  void Logger::setLogColors(bool enable)
  {
    support_colors = enable;
  }
  // EO setLogColors

  // Enable terminal unicode support
  void Logger::setLogUnicode(bool enable)
  {
    support_unicode = enable;
  }
  // EO setLogUnicode

  // Set available columns to break debug text
  void Logger::setLogColumns(size_t columnCount)
  {
    // Clamp into a sensible range
    if (columnCount > 800) { columnCount = 800; }
    else if (columnCount < 40) { columnCount = 40; }
    this->columns = columnCount;
  }
  // EO setLogColumns

  // Precision for numbers to be printed
  //void Logger::setPrecision(int precision)
  //{
  //  epsilon = std::pow(0.1, precision + 1);
  //}
  // EO setPrecision

  // Write warning header to error stream
  const char* Logger::deprecationId(WarningType type)
  {
    switch (type) {
      case WARN_MATH_DIV: return "slash-div";
      case WARN_NUMBER_ARG: return "color-module-compat";
      case WARN_NUMBER_PERCENT: return "function-units";
      case WARN_STRICT_UNARY: return "strict-unary";
      case WARN_GLOBAL_ASSIGN:
      case WARN_GLOBAL_ASSIGN_ROOT: return "new-global";
      case WARN_STRING_CALL: return "call-string";
      case WARN_MOZ_DOC: return "moz-document";
      case WARN_SEL_USELESS:
      case WARN_SEL_USELESS_EXTEND:
      case WARN_SEL_ERROR:
      case WARN_SEL_BOGUS: return "bogus-combinators";
      case WARN_ELSEIF: return "elseif";
      case WARN_ANGLE_CONVERT:
      case WARN_FN_UNITS: return "function-units";
      case WARN_DUPE_VAR_FLAG: return "duplicate-var-flags";
      case WARN_ABS_PERCENT: return "abs-percent";
      case WARN_MS_ALPHA: return "color-module-compat";
      case WARN_FUNCTION_NAME: return "function-name";
      case WARN_IF_FUNCTION: return "if-function";
      case WARN_ADJACENT_COMPOUNDS: return "adjacent-compounds";
      case WARN_COLOR_OPACITY: return "color-opacity";
      case WARN_WITH_PRIVATE: return "with-private";
      case WARN_FEATURE_EXISTS: return "feature-exists";
      case WARN_MISPLACED_REST: return "misplaced-rest";
      case DEPR_COLOR_FUNCTIONS: return "color-functions";
      case DEPR_GLOBAL_BUILTIN: return "global-builtin";
      // These warning types have no deprecation ID to include in the header.
      case WARN_CAPI_FN:
      case WARN_COLOR_ITPL:
      case WARN_DOUBLE_DASH_MIXIN:
      case WARN_DOUBLE_PARENT:
      case WARN_EMPTY_SELECTOR:
      case WARN_RULE:
      case WARNING_TYPE_COUNT:
      default: return nullptr;
    }
  }

  // Write warning header to error stream
  void Logger::writeWarnHead(bool deprecation, WarningType type)
  {
    if (support_colors) {
      logstrm << getTerm(Terminal::yellow);
      if (!deprecation) logstrm << "Warning";
      else logstrm << "Deprecation Warning";
      if (deprecation && deprecationId(type)) {
        logstrm << " [" << deprecationId(type) << "]";
      }
      logstrm << getTerm(Terminal::reset);
    }
    else {
      if (!deprecation) logstrm << "WARNING";
      else logstrm << "DEPRECATION WARNING";
      if (deprecation && deprecationId(type)) {
        logstrm << " [" << deprecationId(type) << "]";
      }
    }
  }
  // EO writeWarnHead

  // Print the `input` string onto the output stream `os` and
  // wrap words around to fit into the given column `width`.
  void print_wrapped(sass::string const& input, size_t width, sass::ostream& os)
  {
    sass::istream in(input);

    size_t current = 0;
    sass::string word;
    size_t spacing = 0;

    while (in >> word) {
      if (current + word.size() > width) {
        os << STRMLF;
        spacing = 0;
        current = 0;
      }
      while (spacing > 0) {
        spacing -= 1;
        current += 1;
        os << ' ';
      }
      os << word; // << ' ';
      current += word.size();
      while (Character::isNewline(static_cast<uint8_t>(in.peek()))) {
        if (in.peek() == '\n') {
          os << STRMLF;
          spacing = 0;
          current = 0;
        }
        in.ignore(1);
      }
      // Check if new line starts with white-space
      while (Character::isSpaceOrTab(static_cast<uint8_t>(in.peek()))) {
        spacing += 1;
        in.ignore(1);
      }
      // Catch case when we have " \n";
      // Or force coders to be careful!?
      // while (Character::isNewline(in.peek())) {
      //   if (in.peek() == '\n') {
      //     os << STRMLF;
      //     spacing = 0;
      //     current = 0;
      //   }
      //   in.ignore(1);
      // }
    }
    if (current != 0) {
      os << STRMLF;
    }
  }
  // EO wrap

  // Print a warning without any SourceSpan (used by @warn)
  void Logger::addWarning(const sass::string& message, WarningType type)
  {
    writeWarnHead(false);
    logstrm << ": ";

    print_wrapped(message, 80, logstrm);
    StackTraces stack(callStack.begin(), callStack.end());
    writeStackTraces(logstrm, stack, "    ", true, 0);
  }
  // EO addWarning

  // Print a debug message without any SourceSpan (used by @debug)
  void Logger::addDebug(const sass::string& message, const SourceSpan& pstate)
  {
    logstrm << pstate.getDebugPath(PWD) << ":" <<
      pstate.getLine() << " DEBUG: " << message;
    logstrm << STRMLF;
  }
  // EO addDebug

  bool Logger::hasReportedWarning(WarningType type) const
  {
    return (type != WARN_RULE) && reported[type];
  }

  // Print a regular warning or deprecation
  void Logger::printWarning(const sass::string& message, const SourceSpan& pstate, WarningType type, bool deprecation)
  {
    // Don't add the position again if it is already the current frame,
    // e.g. for deprecations raised by built-in functions at their call.
    if (!callStack.empty() && callStack.back().pstate == pstate) {
      printWarningInFrame(message, pstate, type, deprecation);
      return;
    }
    CallStackFrame frame(*this, pstate);
    printWarningInFrame(message, pstate, type, deprecation);
  }
  // EO printWarning

  void Logger::printWarningInFrame(
    const sass::string& message,
    const SourceSpan& pstate,
    WarningType type,
    bool deprecation)
  {
    writeWarnHead(deprecation, type);
    logstrm << " on line " << pstate.getLine();
    logstrm << ", column " << pstate.getColumn();
    logstrm << " of " << pstate.getDebugPath(PWD) << ':' << STRMLF;

    // Capped at 80 to keep specs backward compatible
    print_wrapped(message, 80, logstrm);

    logstrm << STRMLF;

    StackTraces stack(callStack.begin(), callStack.end());
    writeStackTraces(logstrm, stack, "    ", true);
  }
  // EO printWarning

  // Format and print source-span
  void Logger::printSourceSpan(
    const SourceSpan& pstate,
    sass::ostream& stream,
    bool unicode)
  {

    // ASCII reporting
    sass::string top(",");
    sass::string upper("/");
    sass::string middle("|");
    sass::string lower("\\");
    sass::string runin("-");
    sass::string bottom("'");

    // Or use Unicode versions
    if (unicode) {
      top = "\xE2\x95\xB7";
      upper = "\xE2\x94\x8C";
      middle = "\xE2\x94\x82";
      lower = "\xE2\x94\x94";
      runin = "\xE2\x94\x80";
      bottom = "\xE2\x95\xB5";
    }

    // now create the code trace (ToDo: maybe have utility functions?)
    if (pstate.getContent() == nullptr) return;

    // Calculate offset positions
    Offset beg = pstate.position;
    Offset end = beg + pstate.span;

    // Line numbers are uint32_t, so the decimal width fits in an int.
    int padding = static_cast<int>(std::to_string(static_cast<uint64_t>(end.line) + 1).size());

    // Do multi-line reporting
    SourceData* source = pstate.getSource();
    if (pstate.span.line > 0 && source != nullptr) {

      sass::vector<sass::string> lines;

      // Fetch all lines we need to print the state //XOXOXO
      for (size_t i = 0; i <= pstate.span.line; i++) {
        sass::string line(source->getLine(pstate.position.line + i));
        lines.emplace_back(line);
      }

      // Write intro line
      stream
        << getTerm(Terminal::blue)
        << std::right << std::setfill(' ')
        << std::setw(padding) << ' '
        << ' ' << top
        << getTerm(Terminal::reset)
        << STRMLF;

      for (size_t i = 0; i < lines.size(); i++) {

        // Right trim the line to report
        StringUtils::makeRightTrimmed(lines[i]);
        // Adjust position if it is impacted
        if (beg.column > lines[i].size())
          beg.column = static_cast<uint32_t>(lines[i].size());

        // Write the line number and the code
        stream
          << getTerm(Terminal::blue)
          << std::right << std::setfill(' ')
          << std::setw(padding) << (beg.line + i + 1)
          << ' ' << middle
          << getTerm(Terminal::reset)
          << ' ';

        // Report the first line
        // Gets a line underneath
        if (i == 0) {

          // Rewind position to last relevant to report cleaner if possible
          while (beg.column > 0 && Character::isWhitespace(static_cast<uint8_t>(lines[i][beg.column - 1]))) beg.column--;

          // Only need a line if not at start
          if (beg.column > 0) {

            // Print the initial code line
            auto line_beg = lines[i].begin();
            Unicode::advance(line_beg, beg.column, lines[i].end());
            lines[i].insert(static_cast<size_t>(line_beg - lines[i].begin()), getTerm(Terminal::red));
            stream << "  " << lines[i] << getTerm(Terminal::reset) << STRMLF;

            // Print the line beneath
            stream
              << getTerm(Terminal::blue)
              << std::right << std::setfill(' ')
              << std::setw(padding) << ' '
              << ' ' << middle << ' '
              << getTerm(Terminal::reset)
              << getTerm(Terminal::red)
              << upper;
            // This needs a loop unfortunately
            size_t cols = beg.column;
            for (size_t n = 0; n < cols + 2; n++) {
              stream << runin;
            }
            // Final indicator
            stream
              << '^'
              << getTerm(Terminal::reset)
              << STRMLF;
          }
          // Just print the code line
          else {
            stream
              << getTerm(Terminal::red)
              << upper << ' ' << lines[i]
              << getTerm(Terminal::reset)
              << STRMLF;
          }
        }
        // Last line might get another indicator line
        else if (i == lines.size() - 1) {

          if (end.column < lines[i].size()) {

            // Print the final code line
            auto line_beg = lines[i].begin();
            Unicode::advance(line_beg, end.column, lines[i].end());
            lines[i].insert(static_cast<size_t>(line_beg - lines[i].begin()), getTerm(Terminal::reset));
            stream << getTerm(Terminal::red) << middle << ' ' << lines[i] << STRMLF;

            // Print the line beneath
            stream
              << getTerm(Terminal::blue)
              << std::right << std::setfill(' ')
              << std::setw(padding) << ' '
              << ' ' << middle << ' '
              << getTerm(Terminal::reset)
              << getTerm(Terminal::red)
              << lower;
            // This needs a loop unfortunately
            for (size_t n = 0; n < end.column; n++) {
              stream << runin;
            }
            // Final indicator
            stream
              << '^'
              << getTerm(Terminal::reset)
              << STRMLF;
          }
          else {
            // Just print the code line
            stream
              << getTerm(Terminal::red)
              << lower << ' ' << lines[i]
              << getTerm(Terminal::reset)
              << STRMLF;
          }
        }
        else {
          // Just print the code line
          stream
            << getTerm(Terminal::red)
            << middle << ' ' << lines[i]
            << getTerm(Terminal::reset)
            << STRMLF;
        }
      }

      // Write outro line
      stream
        << getTerm(Terminal::blue)
        << std::right << std::setfill(' ')
        << std::setw(padding) << ' '
        << ' ' << bottom
        << getTerm(Terminal::reset)
        << STRMLF;

    }
    // Single line reporting
    else {

      sass::string raw = pstate.getSource()->getLine(pstate.position.line);
      sass::string line; utf8::replace_invalid(raw.begin(), raw.end(),
        std::back_inserter(line), unicode ? 0xfffd : '?');

      // Convert to ASCII only string
      if (!unicode) {
        std::replace_if(line.begin(), line.end(),
          Character::isUtf8StartByte, '?');
        line.erase(std::remove_if(line.begin(), line.end(),
          Character::isUtf8Continuation), line.end());
      }

      size_t lhs_len, mid_len; //, rhs_len;
      // Get the sizes (characters) for each part
      mid_len = pstate.span.column;
      lhs_len = pstate.position.column;

      // Normalize tab characters to spaces for better counting
      for (size_t i = line.length(); i != std::string::npos; i -= 1) {
        if (line[i] == '\t') {
          // Adjust highlight positions
          if (i < lhs_len) lhs_len += 3;
          else if (i < lhs_len + mid_len) mid_len += 3;
          // Replace tab with spaces
          line.replace(i, 1, "    ");
        }
      }

      // Split line into parts to report
      // They will be shortened if needed
      sass::string lhs, mid, rhs;
      splitLine(line, lhs_len, mid_len,
        columns - 4 - static_cast<size_t>(padding), lhs, mid, rhs);

      // Get character length of each part
      lhs_len = Unicode::codePointCount(lhs);
      mid_len = Unicode::codePointCount(mid);
      // rhs_len = utf8::distance(rhs.begin(), rhs.end());

      // Report the trace
      stream

        // Write the leading line
        << getTerm(Terminal::blue)
        << std::right << std::setfill(' ')
        << std::setw(padding) << ' '
        << ' ' << top
        << getTerm(Terminal::reset)

        << STRMLF

        // Write the line number
        << getTerm(Terminal::blue)
        << std::right << std::setfill(' ')
        << std::setw(padding) << (beg.line + 1)
        << ' ' << middle
        << getTerm(Terminal::reset)

        << ' '

        // Write the parts
        << lhs
        << getTerm(Terminal::red)
        << mid
        << getTerm(Terminal::reset)
        << rhs

        << STRMLF

        // Write left part of marker line
        << getTerm(Terminal::blue)
        << std::right << std::setfill(' ')
        << std::setw(padding) << ' '
        << ' ' << middle
        << getTerm(Terminal::reset)

        << ' '

        // Write the actual marker
        << sass::string(lhs_len, ' ')
        << getTerm(Terminal::red)
        << sass::string(mid_len ? mid_len : 1, '^')
        << getTerm(Terminal::reset)

        << STRMLF

        // Write the trailing line
        << getTerm(Terminal::blue)
        << std::right << std::setfill(' ')
        << std::setw(padding) << ' '
        << ' ' << bottom
        << getTerm(Terminal::reset)

        << STRMLF;

    }

  }
  // EO printSourceSpan

  // Helper function for `printSourceSpan` to split lines to be printed
  void Logger::splitLine(sass::string line, size_t lhs_len, size_t mid_len,
    size_t columnCount, sass::string& lhs, sass::string& mid, sass::string& rhs) const
  {

    // Get the ellipsis character(s) either in unicode or ASCII
    size_t ellipsis_len = support_unicode ? 1 : 3;
    sass::string ellipsis(support_unicode ? "\xE2\x80\xA6" : "...");

    // Normalize tab characters to spaces for better counting
    for (size_t i = line.length(); i != std::string::npos; i -= 1) {
      if (line[i] == '\t') line.replace(i, 1, "    ");
    }

    // Get line end
    auto line_end = line.end();

    // Get the sizes (characters) for each part
    size_t line_len = Unicode::codePointCount(line);
    // Clamp the highlight to the actual line, so a span that
    // does not fit (e.g. from inconsistent line counting) can
    // never underflow `rhs_len` or advance past the line end.
    if (lhs_len > line_len) lhs_len = line_len;
    if (mid_len > line_len - lhs_len) mid_len = line_len - lhs_len;
    size_t rhs_len = line_len - lhs_len - mid_len;

    // Prepare iterators for left side of highlighted string
    sass::string::iterator lhs_beg = line.begin();
    sass::string::iterator lhs_end = lhs_beg;
    Unicode::advance(lhs_end, lhs_len, line_end);
    // Prepare iterators for right side of highlighted string
    sass::string::iterator rhs_beg = lhs_end;
    sass::string::iterator rhs_end = line.end();
    Unicode::advance(rhs_beg, mid_len, line_end);

    // Create substring of each part
    lhs.append(lhs_beg, lhs_end);
    rhs.append(rhs_beg, rhs_end);
    mid.append(lhs_end, rhs_beg);

    // Trim trailing spaces
    StringUtils::makeRightTrimmed(rhs);

    // Re-count characters after trimming is done
    lhs_len = Unicode::codePointCount(lhs);
    rhs_len = Unicode::codePointCount(rhs);

    // Get how much we want to show at least
    size_t min_left = 12, min_right = 12;
    // But we can't show more than we have
    min_left = std::min(min_left, lhs_len);
    min_right = std::min(min_right, rhs_len);

    // Calculate available size for highlighted part
    size_t mid_max = columnCount - min_left - min_right;

    // Check if middle parts needs shortening
    if (mid_len > mid_max) {
      // Calculate how much we must shorten
      size_t shorten = mid_len - mid_max + ellipsis_len;
      // Get the sizes for left and right parts and adjust for epsilon
      size_t remaining = mid_len - shorten;
      size_t lhs_size = (remaining + 1) / 2;
      size_t rhs_size = remaining / 2;
      // Prepare iterators for later substring operation
      auto lhs_start = mid.begin(), rhs_stop = mid.end();
      sass::string::iterator lhs_stop = lhs_start;
      Unicode::advance(lhs_stop, lhs_size, rhs_stop);
      sass::string::iterator rhs_start = lhs_stop;
      Unicode::advance(rhs_start, shorten, rhs_stop);
      // Recreate shortened middle (highlight) part
      mid = sass::string(lhs_start, lhs_stop) +
        ellipsis + sass::string(rhs_start, rhs_stop);
      // Update middle size (should be mid_max)
      mid_len = lhs_size + rhs_size + ellipsis_len;
    }
    else {
      // We can give some space back
      size_t leftover = mid_max - mid_len;
      // Distribute the leftovers
      // ToDo: do it with math only
      while (leftover) {
        if (min_left < lhs_len) {
          min_left += 1;
          leftover -= 1;
          if (min_right < rhs_len) {
            if (leftover > 0) {
              min_right += 1;
              leftover -= 1;
            }
          }
        }
        else if (min_right < rhs_len) {
          min_right += 1;
          leftover -= 1;
        }
        else {
          break;
        }
      }
    }

    // Shorten left side
    if (min_left < lhs_len) {
      min_left = min_left - ellipsis_len;
      auto beg = lhs.begin(), end = lhs.end();
      Unicode::advance(beg, lhs_len - min_left, end);
      lhs = sass::string(beg, end);
      StringUtils::makeLeftTrimmed(lhs);
      lhs = ellipsis + lhs;
    }

    // Shorten right side
    if (min_right < rhs_len) {
      min_right = min_right - ellipsis_len;
      auto beg = rhs.begin(), end = rhs.begin();
      Unicode::advance(end, min_right, rhs.end());
      rhs = sass::string(beg, end);
      StringUtils::makeRightTrimmed(rhs);
      rhs = rhs + ellipsis;
    }

  }
  // EO splitLine

  // Print `amount` of `traces` to output stream `os`.
  void Logger::writeStackTraces(sass::ostream& os, const StackTraces& traces,
    const sass::string& traceIndent, bool showPos, size_t amount)
  {
    sass::sstream strm;

    // bool first = true;
    size_t max = 0;
    size_t i_beg = traces.size() - 1;
    size_t i_end = sass::string::npos;


    sass::string last("root stylesheet");
    sass::vector<std::pair<sass::string, sass::string>> traced;
    for (size_t i = 0; i < traces.size(); i++) {

      const Traced& trace = traces[i];

      // make path relative to the current directory
      sass::string rel_path(File::abs2rel(trace.getPstate().getAbsPath(), PWD, PWD));

      strm.str(sass::string());
      strm << rel_path << ' ';
      strm << trace.getPstate().getLine();
      strm << ":" << trace.getPstate().getColumn();

      sass::string str(strm.str());
      max = std::max(max, str.length());

      if (i == 0) {
        traced.emplace_back(std::make_pair(
          str, last));
      }
      else if (!traces[i - 1].getName().empty()) {
        last = traces[i - 1].getName();
        if (traces[i - 1].isFn()) last += "()";
        traced.emplace_back(std::make_pair(str, last));
      }
      else {
        traced.emplace_back(std::make_pair(
          str, last));
      }

    }

    i_beg = traces.size() - 1;
    i_end = sass::string::npos;
    const Traced* prev = nullptr;
    for (size_t i = i_beg; i != i_end; i--) {

      const Traced& trace = traces[i];

      // make path relative to the current directory
      sass::string rel_path(File::abs2rel(trace.getPstate().getAbsPath(), PWD, PWD));

      // skip functions on error cases (unsure why ruby sass does this)
      // if (trace.caller.substr(0, 6) == ", in f") continue;

      if (amount == sass::string::npos || amount > 0) {
        if (prev && *prev == trace) continue;
        printSourceSpan(trace.getPstate(), os, support_unicode);
        if (amount > 0) --amount;
        prev = &trace;
      }

      if (showPos) {
        os << traceIndent << std::left << std::setfill(' ') << traced[i].first;
        os << sass::string(max - traced[i].first.size(), ' ') << "  ";
        os << traced[i].second;
        os << STRMLF;
      }

    }

    os << STRMLF;

  }
  // EO writeStackTraces

}
