/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#include "inspect.hpp"

#include <cstring>
#include <clocale>
#include <cfenv>
#include "shim/charconv.hpp"
#include "file.hpp"
#include "ast_css.hpp"
#include "charcode.hpp"
#include "character.hpp"
#include "exceptions.hpp"
#include "ast_values.hpp"
#include "ast_selectors.hpp"
#include "fn_utils.hpp"
#include "modules.hpp"

namespace Sass {

  // Import some namespaces
  using namespace Charcode;
  using namespace Character;

  static bool numberRoundTrips(const char* text, double number)
  {
    const char* decimal = localeconv()->decimal_point;
    // Keep strtod's directed rounding and range errors at the double limits.
    if (std::fegetround() != FE_TONEAREST ||
        std::fabs(number) < (std::numeric_limits<double>::min)() * 10 ||
        std::fabs(number) > (std::numeric_limits<double>::max)() / 10 ||
        decimal[0] == '\0' || decimal[1] != '\0') {
      return strtod(text, nullptr) == number;
    }
    const char* end = text + strlen(text);
    double parsed;
    fast_float::parse_options options(fast_float::chars_format::general,
      decimal[0]);
    auto result = fast_float::from_chars_advanced(text, end, parsed, options);
    if (result.ec == std::errc::result_out_of_range) return false;
    if (result.ec != std::errc() || result.ptr != end)
      throw std::runtime_error("Invalid formatted scientific number");
    return parsed == number;
  }

  void Inspect::write_number(double nr)
  {
    append_string(PrintNumber(nr, outopt));
  }

  // Number of fractional digits of the shortest plain decimal form of
  // a number between -1 and 1 (e.g. 2 for "-0.25") that converts back
  // to the same double. This corresponds to `number.toString()` in
  // dart-sass (after removing any exponent), which decides how it is
  // written in compressed mode (see `formatNumber`).
  static size_t shortestFractionDigits(double nr)
  {
    char buf[64];
    for (int digits = 0; digits < 17; digits++) {
      snprintf(buf, sizeof(buf), "%.*e", digits, nr);
      if (!numberRoundTrips(buf, nr)) continue;
      const char* exp = strchr(buf, 'e');
      int exponent = exp ? sass::atoi(exp + 1) : 0;
      // Zeros after the point plus significant digits
      return static_cast<size_t>((exponent < 0 ? -exponent - 1 : 0) + (digits + 1));
    }
    return sizeof(buf);
  }

  static sass::string formatInspectionNumber(double nr)
  {
    if (nr == 0.0 && std::signbit(nr)) return "-0";
    // Dart's 64-bit double-to-int conversion saturates at the upper bound.
    if (nr == 9223372036854775808.0) return "9223372036854775807";
    if (std::fabs(nr) <= 9223372036854775808.0) {
      double rounded = sass::round(nr);
      if (fuzzyEqualsNumber(nr, rounded)) {
        char integer[64];
        snprintf(integer, sizeof(integer), "%.0f", rounded);
        return sass::string(integer);
      }
    }

    char buf[64];
    for (int digits = 0; digits < 17; digits++) {
      snprintf(buf, sizeof(buf), "%.*e", digits, nr);
      if (numberRoundTrips(buf, nr)) break;
    }
    sass::string significant;
    const char* chr = buf;
    bool negative = *chr == '-';
    if (negative) ++chr;
    for (; *chr && *chr != 'e' && *chr != 'E'; ++chr) {
      if (*chr >= '0' && *chr <= '9') significant += *chr;
    }
    int exponent = *chr ? sass::atoi(chr + 1) : 0;
    int point = exponent + 1;
    sass::string result = negative ? "-" : "";
    if (point <= 0) {
      result += "0.";
      result.append(static_cast<size_t>(-point), '0');
      result += significant;
    }
    else if (static_cast<size_t>(point) >= significant.size()) {
      result += significant;
      result.append(static_cast<size_t>(point) - significant.size(), '0');
      if (std::fabs(nr) < 1e21) result += ".0";
    }
    else {
      size_t pointOffset = static_cast<size_t>(point);
      result.append(significant.data(), pointOffset);
      result += '.';
      result.append(significant.data() + pointOffset, significant.size() - pointOffset);
    }
    return result;
  }

  // Whether dart-sass omits the zero before the decimal point of a number
  // between -1 and 1 in compressed mode. Its `_writeNumber` writes numbers
  // that are shorter than precision + 2 directly, only stripping a leading
  // `0` (so `-0.25` is kept). Longer numbers go through `_writeRounded`,
  // which writes them unchanged if no rounding is needed (keeping the
  // zero, e.g. `0.1234567891`) and otherwise strips it after the minus.
  static bool omitLeadingZero(double nr, int precision)
  {
    size_t fraction = shortestFractionDigits(nr);
    size_t length = (nr < 0 ? 3 : 2) + fraction;
    if (length < static_cast<size_t>(precision) + 2) return nr >= 0;
    return fraction > static_cast<size_t>(precision);
  }

  // Formats a large number (|nr| >= 1e6) like dart-sass: take the shortest
  // decimal representation that converts back to the same double, then
  // round it to [precision] fractional digits. Printing it with "%.10f"
  // shows digits beyond what a double can represent (e.g. we printed
  // "6530020637.921538353" instead of "6530020637.921538").
  static sass::string formatLargeNumber(double nr, int precision, double epsilon)
  {
    char buf[64];
    // Like dart-sass (`fuzzyAsInt` and `int.toString`), (fuzzy) integers
    // that fit into a 64-bit integer are written with all their digits.
    if (std::fabs(nr) < 9223372036854775808.0) {
      double rounded = sass::round(nr);
      if (fuzzyEquals(nr, rounded, epsilon)) {
        snprintf(buf, sizeof(buf), "%.0f", rounded);
        return sass::string(buf);
      }
    }
    for (int digits = 0; digits < 17; digits++) {
      snprintf(buf, sizeof(buf), "%.*e", digits, nr);
      if (numberRoundTrips(buf, nr)) break;
    }
    // Collect the significant digits and the exponent
    // (skipping the locale dependent decimal separator)
    sass::string sig;
    int exponent = 0;
    bool negative = false;
    const char* chr = buf;
    if (*chr == '-') { negative = true; ++chr; }
    for (; *chr && *chr != 'e' && *chr != 'E'; ++chr) {
      if (*chr >= '0' && *chr <= '9') sig += *chr;
    }
    if (*chr) exponent = sass::atoi(chr + 1);
    // The integer part has exponent + 1 digits (exponent >= 6 here)
    size_t intLen = static_cast<size_t>(exponent) + 1;
    if (sig.size() < intLen) sig.append(intLen - sig.size(), '0');
    // Round half up in decimal, like dart-sass's `_writeRounded`
    size_t keep = static_cast<size_t>(precision);
    if (sig.size() - intLen > keep) {
      bool roundUp = sig[intLen + keep] >= '5';
      sig.resize(intLen + keep);
      for (size_t i = sig.size(); roundUp && i > 0; --i) {
        if (sig[i - 1] == '9') sig[i - 1] = '0';
        else { sig[i - 1]++; roundUp = false; }
      }
      if (roundUp) { sig.insert(sig.begin(), '1'); ++intLen; }
    }
    while (sig.size() > intLen && sig.back() == '0') sig.pop_back();
    if (sig.size() > intLen) sig.insert(intLen, 1, '.');
    if (negative) sig.insert(sig.begin(), '-');
    return sig;
  }

  // Format a number with the configured precision and strip trailing
  // zeros of the fractional part. Zeros are only removed after a decimal
  // point (otherwise precision 0 turned "10" into "1"), and we never move
  // before the start of the buffer (previously "0" read uf[-1]).
  static sass::string formatNumber(double nr, const OutputOptions& outopt)
  {
    // Large numbers would show binary noise with "%.10f". Not if a precision
    // beyond what a double can hold was requested (which wants all digits).
    if (std::isfinite(nr) && std::fabs(nr) >= 1e6 && outopt.precision <= 17) {
      return formatLargeNumber(nr, outopt.precision, outopt.epsilon);
    }
    // Avoid streams (precision is clamped, so the result always fits)
    char buf[1024];
    int len = snprintf(buf, sizeof(buf), "%.*f", outopt.precision, nr);
    if (len < 0) return sass::string();
    if (len >= int(sizeof(buf))) len = int(sizeof(buf)) - 1;
    buf[len] = 0;
    // `snprintf` uses the decimal separator of the current C locale
    // (LC_NUMERIC), which the host program may have changed (e.g. to a
    // comma). CSS always needs a dot, otherwise the output is invalid
    // (e.g. "1,5000000000px", the trimming below only knows the dot).
    // The separator may have multiple bytes, the parser does the same.
    const char* separator = localeconv()->decimal_point;
    if (separator && separator[0] && !(separator[0] == '.' && separator[1] == 0)) {
      size_t seplen = strlen(separator);
      if (char* found = strstr(buf, separator)) {
        *found = '.';
        if (seplen > 1) {
          size_t tail = size_t(len) - size_t(found - buf) - seplen;
          memmove(found + 1, found + seplen, tail + 1); // with terminator
          len -= int(seplen - 1);
        }
      }
    }
    // Only trim if there is a fractional part
    if (memchr(buf, '.', size_t(len)) != nullptr) {
      char* end = buf + len - 1;
      // Delete trailing zeros
      while (end > buf && *end == '0') *end-- = 0;
      // Delete trailing decimal separator
      if (*end == '.') *end = 0;
    }
    // Some final cosmetics
    if (buf[0] == '-' && buf[1] == '0' && buf[2] == 0) {
      buf[0] = '0'; buf[1] = 0;
    }
    // Compressed output omits the zero before the decimal point,
    // exactly like dart-sass. Only real output can be compressed,
    // values converted to strings (e.g. `#{0.5}`) never are.
    if (outopt.output_style == SASS_STYLE_COMPRESSED) {
      if (buf[0] == '0' && buf[1] == '.') {
        if (omitLeadingZero(nr, outopt.precision)) {
          return sass::string(buf + 1);
        }
      }
      else if (buf[0] == '-' && buf[1] == '0' && buf[2] == '.') {
        if (omitLeadingZero(nr, outopt.precision)) {
          buf[1] = '-';
          return sass::string(buf + 1);
        }
      }
    }
    return sass::string(buf);
  }
  sass::string Inspect::PrintNumber(double nr, const OutputOptions& outopt)
  {

    // add units later
    // Like dart-sass (since 1.104), an exact negative zero is written as
    // `-0` (numbers that only round to zero are still written as `0`).
    if (nr == 0.0 && std::signbit(nr)) return sass::string("-0");
    return formatNumber(nr, outopt);

  }

  sass::string Inspect::PrintChannel(tl::optional<double> nr, const OutputOptions& outopt)
  {

    if (!nr.has_value()) {
      return str_none;
    }

    // add units later
    return formatNumber(nr.value(), outopt);
  }

  Inspect::Inspect(const OutputOptions& outopt)
    : Emitter(outopt), quotes(true), inspect(false),
      in_pseudo_selector(false), trailingPrev(nullptr)
  {
  }

  //Inspect::Inspect(Logger& logger, const OutputOptions& outopt)
  //  : Emitter(outopt), quotes(true), inspect(false)
  //{
  //}

  void Inspect::acceptCssString(const sass::string& node)
  {
    // append_token(node->text(), node);
    append_string(node);
  }

  void Inspect::visitBlockStatements(CssNode* parent, const CssNodeVector& children)
  {
    append_scope_opener();
    close_on_same_line = acceptCssChildren(parent, children);
    append_scope_closer();
  }

  bool Inspect::acceptCssChildren(CssNode* parent,
    const CssNodeVector& children, bool specialLinefeeds)
  {
    CssNode* outer = trailingPrev;
    trailingPrev = parent;
    size_t visible = 0;
    bool trailing = false;
    for (size_t i = 0, L = children.size(); i < L; ++i) {
      CssNode* child = children[i];
      // Skip invisible children like dart-sass. In compressed
      // mode this includes those that only contain comments
      // (`a { /* c */ }`), which would otherwise print `a{}`.
      if (_IsInvisible(child)) continue;
      if (visible == 0) {
        trailing = isTrailingComment(child, parent);
      }
      size_t written = wbuf.buffer.size();
      child->accept(this);
      // Like dart-sass, only a group end at the root is
      // followed by a blank line (if it printed anything)
      if (parent == nullptr && scheduled_linefeed &&
        output_style() == SASS_STYLE_EXPANDED &&
        written != wbuf.buffer.size()) {
        scheduled_linefeed = child->isGroupEnd() ? 2 : 1;
      }
      if (specialLinefeeds && i < L - 1) append_special_linefeed();
      trailingPrev = child;
      visible += 1;
    }
    trailingPrev = outer;
    // Like dart-sass, write `a { /* c */ }` on one line
    return visible == 1 && trailing;
  }

  // Port of `_isTrailingComment` in dart-sass (serialize.dart)
  bool Inspect::isTrailingComment(CssNode* node, CssNode* previous)
  {
    if (output_style() == SASS_STYLE_COMPRESSED) return false;
    if (previous == nullptr || node->isaCssComment() == nullptr) return false;
    const SourceSpan& cur = node->pstate();
    const SourceSpan& prev = previous->pstate();
    SourceData* source = cur.getSource();
    if (source == nullptr || prev.getSource() == nullptr) return false;
    // Must come from the same file (e.g. not a declaration from a mixin)
    const char* curPath = source->getAbsPath();
    const char* prevPath = prev.getSource()->getAbsPath();
    if (source != prev.getSource() && (curPath == nullptr ||
      prevPath == nullptr || strcmp(curPath, prevPath) != 0)) return false;
    const Offset& start = cur.position;
    const Offset& prevStart = prev.position;
    Offset prevEnd = prev.position + prev.span;
    Offset curEnd = cur.position + cur.span;
    auto before = [](const Offset& a, const Offset& b) {
      return a.line < b.line || (a.line == b.line && a.column < b.column);
    };
    // Node must start after previous; e.g. imports can produce the
    // same node twice in a row (dart-sass: `searchFrom < 0`).
    if (!before(prevStart, start)) return false;
    // If previous doesn't contain us, compare with its last line
    if (before(prevEnd, curEnd)) {
      return start.line == prevEnd.line;
    }
    // Otherwise we are its first child and must be on the same line
    // as its opening brace, which is the last `{` before the comment.
    // If that brace is on the comment's line, it's in the text before
    // the comment. If there's no brace at all, dart-sass compares with
    // the line the parent starts on.
    sass::string line(source->getLine(start.line));
    size_t from = start.line == prevStart.line ? prevStart.column : 0;
    size_t to = std::min(static_cast<size_t>(start.column), line.size());
    if (from < to && line.find('{', from) < to) return true;
    return start.line == prevStart.line;
  }

  template <typename octet_iterator>
  bool Inspect::_tryPrivateUseCharacter(const octet_iterator& begin, const octet_iterator& end, size_t& offset) {
    octet_iterator it = begin + offset;
    if (output_style() == SASS_STYLE_COMPRESSED) return false;
    // check if char is utf8 character
    auto asd = utf8::internal::sequence_length(it);
    if (asd > 1) {
      utf8::utfchar32_t code_point = 0;
      /*auto foo =*/ utf8::internal::decode_next(it, end, code_point);
      // Private use areas of the BMP and the supplementary planes 15 and 16
      if ((code_point >= 0xE000 && code_point <= 0xF8FF) || code_point >= 0xF0000) {
        append_char($backslash);
        // ToDo: do without sstream
        sass::sstream is;
        is << std::hex << code_point;
        append_string(is.str());
        offset += asd - 1;
        // Like dart-sass, separate it from a following hex digit or space
        if (begin + offset + 1 < end) {
          uint8_t next = static_cast<uint8_t>(*(begin + offset + 1));
          if (isHex(next) || next == $space || next == $tab) append_char($space);
        }
        return true;
      }
    }
    return false;
  }


  void Inspect::renderUnquotedString(sass::string_view text)
  {
    // Newlines and non-ASCII bytes need the per-character handling below.
    if (!text.empty()) {
      bool plain = true;
      for (char character : text) {
        uint8_t chr = static_cast<uint8_t>(character);
        if (chr == $lf || chr >= 0x80) {
          plain = false;
          break;
        }
      }
      if (plain) {
        append_string(text);
        return;
      }
    }

    bool afterNewline = false;
    for (size_t i = 0; i < text.size(); i++) {
      uint8_t chr = static_cast<uint8_t>(text[i]);
      switch (chr) {
      case $lf:
        append_char($space);
        afterNewline = true;
        break;

      case $space:
        if (!afterNewline) {
          append_char($space);
        }
        break;

      default:
        afterNewline = false;
        if (chr < 0x80 || !_tryPrivateUseCharacter(text.begin(), text.end(), i)) {
          append_char(chr);
        }
        break;
      }
    }
  }

  void Inspect::renderQuotedString(sass::string_view text, uint8_t quoteCharacter)
  {

    // Scan the string first, dart-sass seems to do some fancy
    // trick by calling itself recursively when it encounters a
    // conflicting quote during the output, throwing away buffers.
    bool includesSingleQuote = text.find($apos) != sass::string::npos;
    bool includesDoubleQuote = text.find($quote) != sass::string::npos;

    // If both quotes are encountered
    if (quoteCharacter == $nul) {
      if (includesSingleQuote) quoteCharacter = $quote;
      else if (includesDoubleQuote) quoteCharacter = $apos;
      else quoteCharacter = $quote;
    }

    append_char(quoteCharacter);

    uint8_t chr, next;
    for (size_t i = 0, iL = text.size(); i < iL; i++) {
      chr = static_cast<uint8_t>(text[i]);
      switch (chr) {
      case $apos:
        if (quoteCharacter == $apos) {
          append_char($backslash);
        }
        append_char($apos);
        break;
      case $quote:
        if (quoteCharacter == $quote) {
          append_char($backslash);
        }
        append_char($quote);
        break;
      // Write newline characters and unprintable ASCII characters as escapes.
      case $nul:
      case $soh:
      case $stx:
      case $etx:
      case $eot:
      case $enq:
      case $ack:
      case $bel:
      case $bs:
      case $lf:
      case $vt:
      case $ff:
      case $cr:
      case $so:
      case $si:
      case $dle:
      case $dc1:
      case $dc2:
      case $dc3:
      case $dc4:
      case $nak:
      case $syn:
      case $etb:
      case $can:
      case $em:
      case $sub:
      case $esc:
      case $fs:
      case $gs:
      case $rs:
      case $us:
      case $del:
        append_char($backslash);
        if (chr > 0xF) append_char(hexCharFor(static_cast<uint8_t>(chr >> 4)));
        append_char(hexCharFor(static_cast<uint8_t>(chr & 0xF)));
        if (iL == i + 1) break;
        next = static_cast<uint8_t>(text[i+1]);
        if (isHex(next) || next == $space || next == $tab) {
          append_mandatory_space();
        }
        break;
      case $backslash:
        append_char($backslash);
        append_char($backslash);
        break;
      default:
        if (chr < 0x80 || !_tryPrivateUseCharacter(text.begin(), text.end(), i)) {
          append_char(chr);
        }
        break;
      }
    }

    append_char(quoteCharacter);

  }
  // EO renderQuotedString

  void Inspect::visitCssMediaRule(CssMediaRule* node)
  {
    append_indentation();
    append_token("@media", node);
    // Like dart-sass, compressed output omits the space if
    // the first query starts with a parenthesis (condition).
    bool space = !isCompressed();
    if (!space && node->queries() != nullptr && !node->queries()->empty()) {
      const auto& first = node->queries()->front();
      const auto& features = first->features();
      space = !first->modifier().empty() || !first->type().empty() ||
        (features.size() == 1 && StringUtils::startsWith(features.front(), "(not ", 5));
    }
    if (space) append_mandatory_space();
    bool joinIt = false;
    if (node->queries() != nullptr)
    {
      for (const auto& query : *node->queries()) {
        if (joinIt) {
          append_comma_separator();
          append_optional_space();
        }
        acceptCssMediaQuery(query);
        joinIt = true;
      }
    }
    // Like dart-sass, always write the space before the block, even
    // if the queries end with the terminating space of an escape
    // (`@media screen\9  {`); the scope opener then adds no other.
    if (!isCompressed()) append_char($space);
    visitBlockStatements(node, node->elements());
  }
  // EO visitCssMediaRule

  void Inspect::visitCssStyleRule(CssStyleRule* node)
  {

    if (!node || node->isInvisibleCss()) return;

    SelectorListObj s = node->selector();

   //  std::cerr << "visit css style rule with box " << node->boxsel()->_inner->dbh() << "\n";

    // if (output_style() == SASS_STYLE_NESTED) {
    //   indentation += node->tabs();
    // }

    if (outopt.source_comments) {
      sass::sstream ss;
      append_indentation();
      sass::string path(File::abs2rel(node->pstate().getAbsPath(), ".", outopt.PWD)); // ToDo: optimize
      ss << "/* line " << node->pstate().getLine() << ", " << path << " */";
      append_string(ss.str());
      append_optional_linefeed();
    }

    // scheduled_crutch = s;
    if (s) visitSelectorList(s);
    // Like dart-sass, always write the space before the block, even
    // if the selector ends with the terminating space of an escape.
    if (s && !s->empty() && !isCompressed()) append_char($space);
    append_scope_opener(node);

    close_on_same_line = acceptCssChildren(node, node->elements());

    // if (output_style() == SASS_STYLE_NESTED) {
    //   indentation -= node->tabs();
    // }
    append_scope_closer(node);
  }
  // EO visitCssStyleRule

  void Inspect::visitCssSupportsRule(CssSupportsRule* rule)
  {
    if (rule == nullptr) return;
    if (rule->isInvisibleCss()) return;

    // if (output_style() == SASS_STYLE_NESTED) {
    //   indentation += rule->tabs();
    // }
    append_indentation();
    append_token("@supports", rule);
    // Like dart-sass, compressed output omits the
    // space if the condition starts with a parenthesis.
    if (isCompressed()) {
      sass::string condition;
      if (String* str = rule->condition()->isaString()) condition = str->value();
      else condition = rule->condition()->toCss();
      if (condition.empty() || condition[0] != $lparen) append_mandatory_space();
    }
    else {
      append_mandatory_space();
    }
//    if (const auto& cond = rule->condition()) {
//      if (const auto& str = cond->isaString()) {
//        const auto& text = str->value();
//        if (text.size() > 0 && text[0] == $lparen) {
//          // Do not add any space in this case
//        } else append_optional_space();
//      } if (cond->isaList()) {
//        // Do not add any space in this case
//      }
//      else append_optional_space();
//    } else
    if (auto str = rule->condition()->isaString()) {
      append_token(str->value(), str);
    }
    else {
      rule->condition()->accept(this);
    }
    append_scope_opener();

    close_on_same_line = acceptCssChildren(rule, rule->elements(), true);

    // if (output_style() == SASS_STYLE_NESTED) {
    //   indentation -= rule->tabs();
    // }

    append_scope_closer();
  }

  void Inspect::acceptCssMediaQuery(CssMediaQuery* query)
  {
    bool joinIt = false;
    if (!query->modifier().empty()) {
      append_string(query->modifier());
      append_mandatory_space();
    }
    if (!query->type().empty()) {
      append_string(query->type());
      joinIt = true;
    }
    bool isFirst = true;
    for (const sass::string& feature : query->features()) {
      if (joinIt) {
        // Like dart-sass, compressed output joins conditions with
        // "and " (no space before), but always uses " and " after
        // the media type.
        if (!isCompressed() || isFirst) append_mandatory_space();
        append_string(query->conjunction() ? "and" : "or");
        append_mandatory_space();
      }
      if (isFirst && StringUtils::startsWith(feature, "(not ", 5)) {
        append_string(sass::string_view(feature).substr(1, feature.size() - 2));
      }
      else {
        append_string(feature);
      }
      joinIt = true;
      isFirst = false;
    }
  }

  void Inspect::visitCssComment(CssComment* c)
  {
    bool important = c->isPreserved();
    if (output_style() == SASS_STYLE_COMPRESSED || output_style() == SASS_STYLE_COMPACT) {
      if (!important) return;
    }
    if (output_style() != SASS_STYLE_COMPRESSED || important) {
      append_indentation();
      append_string(c->text());
      if (indentation == 0) {
        append_mandatory_linefeed();
      }
      else {
        append_optional_linefeed();
      }
    }
  }
  // EO visitCssComment

  void Inspect::visitCssDeclaration(CssDeclaration* node)
  {
    RAII_FLAG(in_declaration, true);
    RAII_FLAG(in_custom_property,
      node->wasCustomProperty());
    // Multi-line values are re-indented relative to the name
    RAII_SIZE(custom_property_column,
      node->pstate().getRawColumn());
    // if (output_style() == SASS_STYLE_NESTED)
    //   indentation += node->tabs();
    append_indentation();
    if (!node->name().empty()) {
      force_next_mapping = true;
      acceptCssString(node->name());
      force_next_mapping = false;
     }
    append_colon_separator();
    if (node->value()) {
      force_next_mapping = true;
      node->value()->accept(this);
      force_next_mapping = false;
    }
    append_delimiter();
    // if (output_style() == SASS_STYLE_NESTED)
    //   indentation -= node->tabs();
  }
  // EO visitCssDeclaration

  bool Inspect::_IsInvisible(CssNode* node) {
    if (inspect) return false;
    if (output_style() == SASS_STYLE_COMPRESSED) {
      return node->isInvisibleHidingComments();
    }
    else {
      return node->isInvisible();
    }
  }

  // statements // visitCssStylesheet
  void Inspect::visitCssRoot(CssRoot* block)
  {
    if (_IsInvisible(block)) return;
    acceptCssChildren(nullptr, block->elements());
  }

  void Inspect::visitCssKeyframeBlock(CssKeyframeBlock* node)
  {
    if (!node->selector().empty()) {
      append_indentation();
      bool addComma = false;
      for (const sass::string& sel : node->selector()) {
        if (addComma) append_comma_separator();
        append_string(sel);
        addComma = true;
      }
    }

    if (!node->isInvisibleCss()) {
      append_scope_opener();
      close_on_same_line = acceptCssChildren(node, node->elements());
      append_scope_closer();
    }
 }

  void Inspect::visitCssAtRule(CssAtRule* node)
  {
    append_indentation();
    if (!node->name().empty()) {
      append_char($at);
      acceptCssString(node->name());
    }
    if (!node->value().empty()) {
      append_mandatory_space();
      acceptCssString(node->value());
    }
    if (node->isChildless()) {
      append_delimiter();
    }
    else {
      visitBlockStatements(node, node->elements());
    }
  }

  void Inspect::visitCssImport(CssImport* import)
  {
    append_indentation();
    add_open_mapping(import, true);
    append_string("@import");
    append_optional_space();
    const sass::string& url(import->url());
    // Like dart-sass (`_writeImportUrl`), compressed output removes the
    // surrounding `url()`, which allows removing the whitespace as well.
    if (isCompressed() && url.size() > 5 && url[0] == 'u') {
      sass::string_view contents = sass::string_view(url).substr(4, url.size() - 5);
      if (contents[0] == $apos || contents[0] == $quote) {
        append_string(contents);
      }
      else {
        // If the URL didn't contain quotes, write them manually
        flush_schedules();
        renderQuotedString(contents);
      }
    }
    else {
      append_string(url);
    }
    if (!import->modifiers().empty()) {
      append_optional_space();
      // CssString* text(import->modifiers());
      // append_token(text->text(), text);
      append_string(import->modifiers());
    }
    add_close_mapping(import, true);
    append_delimiter();
  }

  void Inspect::_writeMapElement(Interpolant* itpl)
  {
    if (Value * value = itpl->isaValue()) {
      bool needsParens = false;
      if (List * list = value->isaList()) {
        needsParens = list->separator() == SASS_COMMA;
        if (list->hasBrackets()) needsParens = false;
      }
      if (needsParens) {
        append_char($lparen);
        value->accept(this);
        append_char($rparen);
      }
      else {
        value->accept(this);
      }
    }
    else if (ItplString* str = itpl->isaItplString()) {
      append_token(str->text(), str);
    }
    else {
      throw std::runtime_error("Expression not evaluated");
    }
  }

  void Inspect::acceptNameSpaceSelector(SelectorNS* selector)
  {
    flush_schedules();
    if (selector->hasNs()) {
      write_string(selector->ns());
      write_char($pipe);
    }
    write_string(selector->name());
  }

  void Inspect::visitCssParentSelector(CssParentSelector* parent)
  {
    flush_schedules();
    append_token("&", parent);
  }

  void Inspect::visitAttributeSelector(AttributeSelector* attribute)
  {
    append_string("[");
    acceptNameSpaceSelector(attribute);
    if (!attribute->op().empty()) {
      append_string(attribute->op());
      // Like dart-sass, an identifier needs a space before the modifier,
      // a quoted string only an optional one (none when compressed).
      if (attribute->isIdentifier() && !StringUtils::startsWith(attribute->value(), "--", 2)) {
        append_string(attribute->value());
        if (attribute->modifier() != 0) {
          append_mandatory_space();
        }
      }
      else {
        renderQuotedString(attribute->value());
        if (attribute->modifier() != 0) {
          append_optional_space();
        }
      }
      if (attribute->modifier() != 0) {
        append_char(static_cast<uint8_t>(attribute->modifier()));
      }
    }
    // add_close_mapping(attribute);
    append_string("]");
  }

  void Inspect::visitClassSelector(ClassSelector* klass)
  {
    // Skip over '.' character
    move_next_mapping(1, 1);
    add_open_mapping(klass, true);
    append_string(klass->name());
    add_close_mapping(klass, true);
  }

  void Inspect::visitComplexSelector(ComplexSelector* complex)
  {
    // Port of `visitComplexSelector` in dart-sass (serialize.dart).
    // In compressed mode there is no whitespace around combinators.
    const SelectorCombinatorVector& leads = complex->leadingCombinators();
    writeSelectorCombinators(leads);
    if (!leads.empty() && !complex->empty()) append_optional_space();
    for (size_t i = 0, L = complex->size(); i < L; i++) {
      CplxSelComponent* component = complex->get(i);
      visitSelectorComponent(component);
      if (i != L - 1 && (!isCompressed() || component->combinators().empty())) {
        append_mandatory_space();
      }
    }
    schedule_mapping(nullptr);
  }

  void Inspect::visitSelectorComponent(CplxSelComponent* comp)
  {
    if (CompoundSelector* compound = comp->selector()) {
      visitCompoundSelector(compound);
    }
    if (!comp->combinators().empty()) append_optional_space();
    writeSelectorCombinators(comp->combinators());
  }

  void Inspect::writeSelectorCombinators(const SelectorCombinatorVector& combinators)
  {
    for (size_t i = 0; i < combinators.size(); i++) {
      if (i > 0 && !isCompressed()) append_mandatory_space();
      visitSelectorCombinator(combinators[i]);
    }
  }

  void Inspect::visitCompoundSelector(CompoundSelector* compound)
  {

    size_t position = wbuf.buffer.size();

    // Unresolved parent selectors (e.g. at the root of the document)
    // are written as is (like dart-sass, they refer to the scoping root).
    if (compound->withExplicitParent()) {
      append_string("&");
    }

    for (const SimpleSelectorObj& item : compound->elements()) {
      item->accept(this);
    }

    // If we emit an empty compound, it's because all of the
    // components got optimized out because they match all
    // selectors, so we just emit the universal selector.
    if (position == wbuf.buffer.size()) {
      write_char($asterisk);
    }

    // Add the post line break (from ruby sass)
    // Dart sass uses another logic for newlines
    if (output_style() != SASS_STYLE_COMPACT) {
      if (compound->hasPostLineBreak()) {
        append_optional_linefeed();
      }
    }
  }

  void Inspect::visitSelectorCombinator(SelectorCombinator* combinator)
  {
    // Whitespace around it is handled by `visitComplexSelector`
    switch (combinator->combinator()) {
      case SelectorPrefix::CHILD: append_string(">"); break;
      case SelectorPrefix::SIBLING: append_string("+"); break;
      case SelectorPrefix::FOLLOWING: append_string("~"); break;
    }
  }

  void Inspect::visitIDSelector(IDSelector* id)
  {
    // Skip over '#' character
    move_next_mapping(1, 1);
    append_token(id->name(), id);
  }

  void Inspect::visitPlaceholderSelector(PlaceholderSelector* placeholder)
  {
    append_token(placeholder->name(), placeholder);
  }

  void Inspect::visitPseudoSelector(PseudoSelector* pseudo)
  {

    if (SelectorList* sel = pseudo->selector()) {
      if (pseudo->name() == "not") {
        if (sel->empty()) {
          return;
        }
      }
    }

    if (pseudo->name() != "") {
      append_string(":");
      if (pseudo->isSyntacticElement()) {
        append_string(":");
      }
      append_token(pseudo->name(), pseudo);
      // this whole logic can be done simpler!? copy object?
      if (pseudo->selector() || !pseudo->argument().empty() || pseudo->hasEmptyArguments()) {
        append_string("(");
        parentheses_opened = true;
        append_string(pseudo->argument());
        if (pseudo->selector() && !pseudo->argument().empty()) {
          if (!pseudo->selector()->empty() &&
              !pseudo->argument().empty()) {
            append_mandatory_space();
          }
        }
        bool was_comma_array = in_comma_array;
        bool was_in_pseudo = in_pseudo_selector;
        in_comma_array = false;
        in_pseudo_selector = true;
        if (pseudo->selector()) {
          visitSelectorList(pseudo->selector());
        }
        in_pseudo_selector = was_in_pseudo;
        in_comma_array = was_comma_array;
        scheduled_space = 0;
        append_string(")");
      }
    }
  }

  void Inspect::visitSelectorList(SelectorList* list)
  {
    if (list->empty()) {
      return;
    }

    bool was_comma_array = in_comma_array;
    // probably ruby sass equivalent of element_needs_parens
    if (!in_declaration && in_comma_array) {
      append_string("(");
      parentheses_opened = true;
    }

    if (in_declaration) in_comma_array = true;
    bool first = true;
    for (size_t i = 0, L = list->size(); i < L; ++i) {


      if (list->get(i) == nullptr) continue;
      if (!inspect && list->get(i)->isInvisible()) continue;
      bool firstInList = first;
      if (first) {
        // The opening parenthesis of a pseudo selector
        // already follows the indented outer selector.
        if (!in_pseudo_selector) append_indentation();
      }
      else {
        scheduled_space = 0;
        append_comma_separator();
      }
      first = false;
      if ((!in_pseudo_selector || !firstInList) && list->get(i)->hasPreLineFeed()) {
        append_optional_linefeed();
        if (output_style() != SASS_STYLE_COMPACT)
          append_indentation();
      }
      visitComplexSelector(list->get(i));
    }

    in_comma_array = was_comma_array;
    // probably ruby sass equivalent of element_needs_parens
    if (!in_declaration && in_comma_array) {
      scheduled_space = 0;
      append_string(")");
    }
  }

  void Inspect::visitTypeSelector(TypeSelector* type)
  {
    add_open_mapping(type, true);
    acceptNameSpaceSelector(type);
    add_close_mapping(type, true);
  }

  // Returns whether [value] needs parentheses as an
  // element in a list with the given [separator].
  static bool _elementNeedsParens(SassSeparator separator, const Value* value) {
    if (const List * list = value->isaList()) {
      if (list->size() < 2) return false;
      if (list->hasBrackets()) return false;
      switch (separator) {
      case SASS_COMMA:
        return list->separator() == SASS_COMMA;
      case SASS_DIV:
        return list->separator() == SASS_COMMA ||
          list->separator() == SASS_DIV;
      // Space and undetermined separators parenthesize any separated sublist.
      case SASS_SPACE:
      case SASS_UNDEF:
      default:
        return list->separator() != SASS_UNDEF;
      }
    }
    return false;
  }

  static sass::string _separatorString(SassSeparator separator, bool compressed) {
    switch (separator) {
    case SASS_SPACE:
      return " ";
    case SASS_COMMA:
      return compressed ? "," : ", ";
    case SASS_DIV:
      return compressed ? "/" : " / ";
    // An undetermined separator has nothing to serialize.
    case SASS_UNDEF:
    default:
      return "";
    }
  }

  void Inspect::visitList(List* list)
  {
    VALUE_NESTING_GUARD();
    // Handle empty case
    if (list->empty()) {
      if (list->hasBrackets()) {
        append_char($lbracket);
        append_char($rbracket);
      }
      else {
        append_char($lparen);
        append_char($rparen);
      }
      return;
    }

    bool preserveComma = inspect &&
      list->size() == 1 &&
      (list->separator() == SASS_COMMA ||
        list->separator() == SASS_DIV);

    if (list->hasBrackets()) {
      append_char($lbracket);
    }
    else if (preserveComma) {
      append_char($lparen);
    }

    const ValueVector& values(list->elements());

    bool first = true;
    sass::string joiner = _separatorString(list->separator(),
      output_style() == SASS_STYLE_COMPRESSED);

    for (Value* value : values) {
      // Only print `null` when inspecting
      if (!inspect && value->isBlank()) continue;
      if (first == false) {
        append_string(joiner);
      }
      else {
        first = false;
      }
      if (inspect) {
        bool needsParens = _elementNeedsParens(
          list->separator(), value);
        if (needsParens) {
          append_char($lparen);
        }
        value->accept(this);
        if (needsParens) {
          append_char($rparen);
        }
      }
      else {
        value->accept(this);
      }
    }

    if (preserveComma) {
      if (list->separator() == SASS_DIV) {
        append_char($slash);
      }
      else {
        append_char($comma);
      }
      if (!list->hasBrackets()) {
        append_char($rparen);
      }
    }

    if (list->hasBrackets()) {
      append_char($rbracket);
    }
  }

  void Inspect::acceptInterpolation(Interpolation* node)
  {
    // throw std::runtime_error("Interpolation");
    for (Interpolant* itpl : node->elements()) {
      if (ItplString* str = itpl->isaItplString()) {
        append_token(str->text(), str);
      }
      else if (Value* value = itpl->isaValue()) {
        value->accept(this);
      }
      else {
        throw std::runtime_error("Expression not evaluated");
      }
    }
  }

  void Inspect::visitFunction(Function* value)
  {
    append_token("get-function", value);
    append_string("(");
    parentheses_opened = true;
    Callable* fn = value->callable();
    // Like dart-sass, names are serialized as quoted strings
    // (e.g. the backslash of an escaped name is escaped too)
    if (fn == nullptr) append_string("NULL");
    else renderQuotedString(fn->name());
    append_string(")");
  }


  // T visitBoolean(Boolean value);
  void Inspect::visitBoolean(Boolean* value)
  {
    // output the final token
    append_token(value->value() ? "true" : "false", value);
  }

  // static bool is_hex_doublet(double n)
  // {
  //   return n == 0x00 || n == 0x11 || n == 0x22 || n == 0x33 ||
  //     n == 0x44 || n == 0x55 || n == 0x66 || n == 0x77 ||
  //     n == 0x88 || n == 0x99 || n == 0xAA || n == 0xBB ||
  //     n == 0xCC || n == 0xDD || n == 0xEE || n == 0xFF;
  // }

  // static bool is_color_doublet(double r, double g, double b)
  // {
  //   return is_hex_doublet(r) && is_hex_doublet(g) && is_hex_doublet(b);
  // }

  void Inspect::_writeHsl(Color* color)
  {

    ColorObj hsl = color->toSpace(ColorSpaces::hsl, color->pstate());

    // write space/lf
    flush_schedules();

    if (fuzzyEquals(color->alpha().value_or(1), 1, outopt.epsilon)) {
      write_string("hsl(");
      write_channel(hsl->channel(str_hue), nullptr);
      append_comma_separator();
      write_channel(hsl->channel(str_saturation), "%");
      append_comma_separator();
      write_channel(hsl->channel(str_lightness), "%");
      write_string(")");
    }
    else {
      write_string("hsla(");
      write_channel(hsl->channel(str_hue), nullptr);
      append_comma_separator();
      write_channel(hsl->channel(str_saturation), "%");
      append_comma_separator();
      write_channel(hsl->channel(str_lightness), "%");
      append_comma_separator();
      write_channel(hsl->channel(str_alpha), nullptr);
      write_string(")");
    }
  }

  void Inspect::_writeHwb(Color* color)
  {

    ColorObj hwb = color->toSpace(ColorSpaces::hwb, color->pstate());

    // write space/lf
    flush_schedules();

    if (fuzzyEquals(color->alpha().value_or(1), 1, outopt.epsilon)) {
      write_string("hwb(");
      write_channel(hwb->channel(str_hue), nullptr);
      append_comma_separator();
      write_channel(hwb->channel(str_whiteness), nullptr);
      append_comma_separator();
      write_channel(hwb->channel(str_blackness), nullptr);
      write_string(")");
    }
    else {
      write_string("hwba(");
      write_channel(hwb->channel(str_hue), nullptr);
      append_comma_separator();
      write_channel(hwb->channel(str_whiteness), nullptr);
      append_comma_separator();
      write_channel(hwb->channel(str_blackness), nullptr);
      append_comma_separator();
      write_channel(hwb->channel(str_alpha), nullptr);
      write_string(")");
    }
  }

  // Like dart-sass, which writes integer rgb channels as ints,
  // never print negative zero for them (adding +0 turns -0 to 0).
  static double intChannel(double channel) { return channel + 0.0; }

  // Like dart-sass (1.101.4), rgb channels are written as integers if they
  // are all (fuzzy) integers, otherwise as (decimal) percentages, since
  // older browsers don't support decimal non-percent channels.
  sass::string Inspect::_rgbChannels(const Color* rgb, const char* separator)
  {
    double r = rgb->getChannel0(), g = rgb->getChannel1(), b = rgb->getChannel2();
    sass::string ss;
    // Like dart-sass (`_asInt`), channels must be exact integers in CSS output
    // (only when inspecting they may be fuzzy integers)
    auto isInt = [this](double nr) { return inspect ? fuzzyIsInt(nr, outopt.epsilon)
      : (std::isfinite(nr) && std::round(nr) == nr); };
    if (isInt(r) && isInt(g) && isInt(b)) {
      ss += PrintNumber(intChannel(r), outopt); ss += separator;
      ss += PrintNumber(intChannel(g), outopt); ss += separator;
      ss += PrintNumber(intChannel(b), outopt);
    }
    else {
      ss += PrintNumber(r * 100 / 255, outopt); ss += "%"; ss += separator;
      ss += PrintNumber(g * 100 / 255, outopt); ss += "%"; ss += separator;
      ss += PrintNumber(b * 100 / 255, outopt); ss += "%";
    }
    return ss;
  }

  void Inspect::_writeRgb(Color* color)
  {
    sass::string ss;
    ColorObj rgb = color->toSpace(ColorSpaces::rgb, color->pstate());
    if (fuzzyEquals(color->alpha().value_or(1.0), 1, outopt.epsilon)) {
      ss += "rgb(";
      ss += _rgbChannels(rgb, ", ");
      ss += ")";
    }
    else {
      ss += "rgba(";
      ss += _rgbChannels(rgb, ", "); ss += ", ";
      ss += PrintNumber(intChannel(rgb->channel(str_alpha)), outopt); ss += ")";
    }
    append_token(ss, color);
  }

  bool Inspect::_canUseHexForChannel(double channel)
  {
    return fuzzyIsInt(channel, outopt.epsilon) &&
      fuzzyLessThan(channel, 256, outopt.epsilon) &&
      fuzzyGreaterThanOrEquals(channel, 0, outopt.epsilon);
  }

  bool Inspect::_canUseHexForColor(const Color* rgb)
  {
    if (rgb->space() == ColorSpaces::rgb) {
      return _canUseHexForChannel(rgb->getChannel0()) &&
        _canUseHexForChannel(rgb->getChannel1()) &&
        _canUseHexForChannel(rgb->getChannel2());
    }
    return false;
  }

  static uint8_t hexCharFor(int number) {
    // return number < 0xA ? $0 + number : $a - 0xA + number;
    return static_cast<uint8_t>(number < 0xA ? 0x30 + number : 0x61 - 0xA + number);
  }

  void Inspect::_writeHexComponent(int color) {
    write_char(hexCharFor(color >> 4));
    write_char(hexCharFor(color & 0xF));
  }

  // Writes an opaque rgb color with integer channels in its shortest form
  // (name, short hex or hex) and returns true, or returns false if it can't
  // be written as hex. Port of `_tryIntegerRgb` in dart-sass (compressed).
  bool Inspect::_tryIntegerRgb(const Color* rgb)
  {
    if (!_canUseHexForColor(rgb)) return false;
    int red = (int)sass::round(rgb->getChannel0());
    int green = (int)sass::round(rgb->getChannel1());
    int blue = (int)sass::round(rgb->getChannel2());
    auto symmetrical = [](int c) { return (c & 0xF) == (c >> 4); };
    bool shortHex = symmetrical(red) && symmetrical(green) && symmetrical(blue);
    const char* name = color_to_name(red * 0x10000 + green * 0x100 + blue);
    flush_schedules();
    if (name != nullptr && strlen(name) <= (shortHex ? 4u : 7u)) {
      write_string(name);
    }
    else if (shortHex) {
      write_char('#');
      write_char(hexCharFor(red & 0xF));
      write_char(hexCharFor(green & 0xF));
      write_char(hexCharFor(blue & 0xF));
    }
    else {
      write_char('#');
      _writeHexComponent(red);
      _writeHexComponent(green);
      _writeHexComponent(blue);
    }
    return true;
  }

  void Inspect::_writeLegacyColor(Color* color)
  {

    // std::cerr << "write legacy color " << color->debug() << "\n";

    // Check if resulting color is considered fully opaque
    bool opaque = fuzzyEquals(color->alpha().value_or(1), 1, outopt.epsilon);

    if (!color->space().isBounded()) return;

    if (outopt.output_style == SASS_STYLE_COMPRESSED) {
      // std::cerr << "COMPRESSED OUTPUT\n";
    }

    // std::cerr << "IS IN GAMUT " << color->isInGamut() << "\n";

    // Out-of-gamut colors can _only_ be represented accurately as HSL, because
    // only HSL isn't clamped at parse time (except negative saturation which
    // isn't necessary anyway).
    if (!color->isInGamut()) { //  && !inspect
      _writeHsl(color);
      return;
    }

    // In compressed mode, emit colors in the shortest representation
    // possible, exactly like dart-sass (`_writeLegacyColor`).
    if (outopt.output_style == SASS_STYLE_COMPRESSED && !inspect) {
      ColorObj rgb = color->toSpace(ColorSpaces::rgb, color->pstate());
      if (opaque && _tryIntegerRgb(rgb)) return;
      ColorObj hsl = color->toSpace(ColorSpaces::hsl, color->pstate());
      // Build both representations and use the shorter one (like dart-sass,
      // adding two characters for HSL for the %s on saturation and lightness)
      sass::string alpha;
      if (!opaque) {
        alpha += ',';
        alpha += PrintNumber(color->alpha().value_or(1), outopt);
      }
      sass::string rgbcss(opaque ? "rgb(" : "rgba(");
      rgbcss += _rgbChannels(rgb, ","); rgbcss += alpha; rgbcss += ')';
      sass::string hslcss(opaque ? "hsl(" : "hsla(");
      hslcss += PrintNumber(hsl->getChannel0(), outopt); hslcss += ',';
      hslcss += PrintNumber(hsl->getChannel1(), outopt); hslcss += "%,";
      hslcss += PrintNumber(hsl->getChannel2(), outopt); hslcss += '%';
      hslcss += alpha; hslcss += ')';
      sass::string css(rgbcss.size() <= hslcss.size() + 2 ? rgbcss : hslcss);
      flush_schedules();
      append_token(css, color);
      return;
    }

    if (color->space() == ColorSpaces::hsl) {
      _writeHsl(color);
      return;
    }
    else if (inspect && color->space() == ColorSpaces::hwb) {
      _writeHwb(color);
      return;
    }

    // Maybe force format to rgb or use original
    if (!color->disp().empty()) {
      append_string(color->disp());
      return;
    }

    if (color->forceRgb) {
      _writeRgb(color);
      return;
    }

    if (opaque) {
      if (ColorObj rgba = color->toSpace(ColorSpaces::rgb, color->pstate())) {
        // double a = sass::round(sass::round(rgba->getChannel0() * sass::iepsilon) * sass::epsilon);
        // double b = sass::round(sass::round(rgba->getChannel1() * sass::iepsilon) * sass::epsilon);
        // double c = sass::round(sass::round(rgba->getChannel2() * sass::iepsilon) * sass::epsilon);
        // cannot round, we need to check if it is either within fuzzy range of ceil or floor

        if (fuzzyIsInt(rgba->getChannel0(), outopt.epsilon) &&
          fuzzyIsInt(rgba->getChannel1(), outopt.epsilon) &&
          fuzzyIsInt(rgba->getChannel2(), outopt.epsilon)) {

          long a = fuzzyRound(rgba->getChannel0(), outopt.epsilon);
          long b = fuzzyRound(rgba->getChannel1(), outopt.epsilon);
          long c = fuzzyRound(rgba->getChannel2(), outopt.epsilon);
          int numval = a * 0x10000 + b * 0x100 + c;
          if (const char* disp = color_to_name(numval)) {

            // Fix something that is actually correct to pass tests
            // Adjust the spec tests once we figure out how to proceed
            append_string(disp);
            return;
          }
        }

        if (_canUseHexForColor(rgba)) {
          flush_schedules();
          write_char('#');
          _writeHexComponent((int)sass::round(rgba->getChannel0()));
          _writeHexComponent((int)sass::round(rgba->getChannel1()));
          _writeHexComponent((int)sass::round(rgba->getChannel2()));
          return;
        }
      }

      //if (Color* rgb = color->toSpace(ColorSpace::rgb, color->pstate())) {
        // if (color_to_name(rgb))
      //}
      // if (color_to_name()
    }

    if (color->space() == ColorSpaces::hwb) {
      _writeHsl(color);
    }
    // else if (color->parsed() && !color->isaColorHwba()) {
    //   std::cerr << "FOOBAR\n";
    // }
    else {
      // std::cerr << "BAZ\n";
      _writeRgb(color);
      return;
    }

  }

  void Inspect::_maybeWriteSlashAlpha(const Color* color)
  {
    auto alpha = color->alpha();
    if (!alpha.has_value()) {
      append_optional_space();
      append_char('/');
      append_optional_space();
      append_string("none");
    }
    else if (!fuzzyEquals(alpha.value(), 1, outopt.epsilon)) {
      append_optional_space();
      append_char('/');
      append_optional_space();
      append_string(PrintNumber(alpha.value(), outopt));
    }
  }

  // Writes [color] using the `color()` function syntax.
  void Inspect::_writeColorFunction(const Color* color)
  {
    if (color->space() == ColorSpaces::rgb ||
        color->space() == ColorSpaces::hsl ||
        color->space() == ColorSpaces::hwb ||
        color->space() == ColorSpaces::lab ||
        color->space() == ColorSpaces::oklab ||
        color->space() == ColorSpaces::lch ||
        color->space() == ColorSpaces::oklch)
    {
      // Callers handle these spaces themselves (dart-sass asserts as well)
      SASS_ASSERT(false, "Wrong color space for writeColorFunction");
    }

    append_string("color(");
    append_string(color->space().name());
    append_mandatory_space();
    write_channel(color->getChannel0OrNull(), nullptr);
    append_mandatory_space();
    write_channel(color->getChannel1OrNull(), nullptr);
    append_mandatory_space();
    write_channel(color->getChannel2OrNull(), nullptr);
    _maybeWriteSlashAlpha(color);
    append_string(")");
  }

  bool Emitter::isRelativeColor(const Color* color) const
  {
    const ColorSpace& space = color->space();
    if (space == ColorSpaces::lab || space == ColorSpaces::lch)
    {
      return !fuzzyInRange(color->getChannel0(), 0.0, 100.0, outopt.epsilon);
    }
    else if (space == ColorSpaces::oklab || space == ColorSpaces::oklch)
    {
      return !fuzzyInRange(color->getChannel0(), 0.0, 1.0, outopt.epsilon)
        && !color->isChannel1Missing() && !color->isChannel2Missing();
    }
    return false;
  }

  // T visitColorRGBA(SassColor value);
  void Inspect::visitColor(Color* color)
  {
    
    // Never null (`isaColor` of a color returns itself)
    auto spaced = color->isaColor();
    if (spaced == nullptr) return;


    // Get the associated color space
    const ColorSpace& space = spaced->space();
    // std::cerr << "visitColor " << spaced->debug() << "\n";

    if (spaced->space() == ColorSpaces::rgb || spaced->space() == ColorSpaces::hsl || spaced->space() == ColorSpaces::hwb) {
      if (!spaced->isChannel0Missing() && !spaced->isChannel1Missing() && !spaced->isChannel2Missing() && !spaced->isAlphaMissing()) {
        _writeLegacyColor(spaced);
        return;
      }
    }

    if (space == ColorSpaces::rgb) {
      append_string("rgb(");
      write_channel(spaced->getChannel0OrNull(), nullptr);
      append_mandatory_space();
      write_channel(spaced->getChannel1OrNull(), nullptr);
      append_mandatory_space();
      write_channel(spaced->getChannel2OrNull(), nullptr);
      _maybeWriteSlashAlpha(spaced);
      append_string(")");
    }

    else if (space == ColorSpaces::hsl || space == ColorSpaces::hwb) {
      append_string(space.name());
      append_string("(");
      write_channel(spaced->getChannel0OrNull(),
        isCompressed() ? nullptr : "deg");
      append_mandatory_space();
      write_channel(spaced->getChannel1OrNull(), "%");
      append_mandatory_space();
      write_channel(spaced->getChannel2OrNull(), "%");
      _maybeWriteSlashAlpha(spaced);
      append_string(")");
    }

    else if (isRelativeColor(spaced)) {

      if ((space == ColorSpaces::lab || space == ColorSpaces::lch) &&
        (spaced->isChannel1Missing() || spaced->isChannel2Missing())) {
        append_string(space.name());
        append_string("(from ");
        append_string(isCompressed() ? "red" : "black");
        append_mandatory_space();
        if (spaced->isChannel0Missing()) {
          append_string("none");
        }
        else if (space._channels[0].isLinear && !isCompressed()) {
          double max = space._channels[0].max;
          append_string(PrintChannel(spaced->getChannel0() * 100 / max, outopt));
          write_string("%");
        }
        else {
          write_channel(spaced->getChannel0OrNull(), nullptr);
        }
        append_mandatory_space();
        write_channel(spaced->getChannel1OrNull(), nullptr);
        append_mandatory_space();
        write_channel(spaced->getChannel2OrNull(),
          space._channels[2].isPolarAngle && !isCompressed() ? "deg" : nullptr);
        _maybeWriteSlashAlpha(spaced);
        append_string(")");
      }
      else {
        append_string("color-mix(in ");
        append_string(spaced->space().name());
        append_comma_separator();
        // The XYZ space has no gamut restrictions, so we use it to represent
        // the out-of-gamut color before converting into the target space.
        ColorObj converted = spaced->toSpace(ColorSpaces::xyzd65, spaced->pstate());
        _writeColorFunction(converted);
        append_optional_space();
        append_string("100%");
        append_comma_separator();
        // Like dart-sass, use the shorter name when compressed
        append_string(isCompressed() ? "red" : "black");
        append_string(")");
      }
    }

    // We know these spaces have first channel as convenient percent
    else if (space == ColorSpaces::lab || space == ColorSpaces::oklab ||
      space == ColorSpaces::lch || space == ColorSpaces::oklch) {

      add_open_mapping(color, true);

      write_string(space.name());
      append_string("(");

      // parentheses_opened = true;
      if (spaced->isChannel0Missing()) {
        append_string("none");
      }
      // dart-sass writes the raw channel (no percent) when compressed
      else if (space._channels[0].isLinear && !isCompressed()) {
        double max = space._channels[0].max;
        append_string(PrintChannel(spaced->getChannel0() * 100 / max, outopt));
        write_string("%");
      }
      else {
        write_channel(spaced->getChannel0OrNull(), nullptr);
      }
      append_mandatory_space();
      write_channel(spaced->getChannel1OrNull(), nullptr);
      append_mandatory_space();

      bool polar = space._channels[2].isPolarAngle;
      write_channel(spaced->getChannel2OrNull(),
        polar && !isCompressed() ? "deg" : nullptr);

      _maybeWriteSlashAlpha(spaced);

      append_string(")");

      add_close_mapping(color, true);


    }
    else {
      _writeColorFunction(spaced);
    }

  }
  // EO visitColorRGBA

  void Inspect::visitMap(Map* value)
  {
    VALUE_NESTING_GUARD();
    if (value->empty()) {
      append_string("()");
      return;
    }
    bool items_output = false;
    append_string("(");
    parentheses_opened = true;
    #if SassSortMapKeysOnOutput
    auto keys = value->keys();
    std::sort(keys.begin(), keys.end(),
      [](const ValueObj& a, const ValueObj& b) {
        return a->toString() < b->toString();
      });
    for (auto key : keys) {
      const auto& kv = *value->find(key);
    #else
    for (const auto& kv : value->elements()) {
    #endif
      if (items_output) append_comma_separator();
      _writeMapElement(kv.first);
      append_colon_separator();
      _writeMapElement(kv.second);
      items_output = true;
    }
    append_string(")");
  }

  void Inspect::visitNull(Null* value)
  {
    if (output_style() == SASS_STYLE_TO_CSS) return;
    append_token("null", value);
  }

  void Inspect::visitCalculation(Calculation* value)
  {
    append_string(value->name());
    append_string("(");
    parentheses_opened = true;
    bool first = true;
    for (AstNode* node : value->arguments()) {
      if (node == nullptr) continue;
      if (!first) {
        append_comma_separator();
        append_optional_space();
      }
      _writeCalculationValue(node, false);
      first = false;
    }
    append_string(")");
  }

  void Inspect::_writeCalculationUnits(Units* units)
  {
    append_string(units->unit());
  }

  static int OpPrecedence(SassOperator op) {
    switch (op) {
      case ADD: return 1;
      case SUB: return 1;
      case MUL: return 2;
      case DIV: return 2;
      // Other operators do not have a CSS calculation precedence here.
      case AND:
      case ASSIGN:
      case EQ:
      case GT:
      case GTE:
      case IESEQ:
      case LT:
      case LTE:
      case MOD:
      case NEQ:
      case OR:
      default: return 0;
    }
  }

  static bool _parenthesizeCalculationRhs(
    SassOperator outer, SassOperator right)
  {
    if (outer == DIV) return true;
    if (outer == ADD) return false;
    return right == ADD || right == SUB;

  }

  static bool _parenthesizeCalculationRhsDiv(AstNode* rhs)
  {
    if (auto nr = dynamic_cast<Number*>(rhs)) {
      return std::isfinite(nr->value())
        ? nr->isValidCssUnit() == false
        : nr->hasUnits();
    }
    return false;
  }

  // Like dart-sass `_writeCalculationUnits`: writes the numerator units
  // (from [skip]) as ` * 1unit` and the denominator units as ` / 1unit`.
  void Inspect::_writeCalcUnits(const Number* nr, size_t skip)
  {
    for (size_t i = skip; i < nr->numerators.size(); i += 1) {
      append_optional_space(); append_string("*"); append_optional_space();
      append_string("1"); append_string(nr->numerators[i]);
    }
    for (const auto& unit : nr->denominators) {
      append_optional_space(); append_string("/"); append_optional_space();
      append_string("1"); append_string(unit);
    }
  }

  void Inspect::_writeCalculationValue(AstNode* node, bool wrap)
  {
    if (auto nr = dynamic_cast<Number*>(node)) {
      // Like dart-sass, non-finite numbers and numbers with complex units
      // are written with their units as operands (no error, since 1.96).
      if (std::isnan(nr->value()) || std::isinf(nr->value())) {
        if (std::isnan(nr->value())) append_string(nr->value() < 0 ? "-NaN" : "NaN");
        else append_string(nr->value() < 0 ? "-infinity" : "infinity");
        _writeCalcUnits(nr, 0);
        return;
      }
      if (nr->isValidCssUnit()) {
        nr->accept(this);
      }
      else {
        append_string(inspect ? formatInspectionNumber(nr->value())
                              : PrintNumber(nr->value(), outopt));
        if (!nr->numerators.empty()) append_string(nr->numerators[0]);
        _writeCalcUnits(nr, nr->numerators.empty() ? 0 : 1);
      }
    }
    else if (auto op = dynamic_cast<CalcOperation*>(node)) {
      auto lcalc = dynamic_cast<CalcOperation*>(op->left().ptr());
      auto rcalc = dynamic_cast<CalcOperation*>(op->right().ptr());
      bool pl = lcalc != nullptr && OpPrecedence(lcalc->op()) < OpPrecedence(op->op());

      if (pl) append_string("(");
      parentheses_opened = pl;
      _writeCalculationValue(op->left());
      if (pl) append_string(")");

      // CSS requires whitespace around `+` and `-` in calculations,
      // so only `*` and `/` may lose it in compressed mode (dart-sass:
      // `!_isCompressed || operator.precedence == 1`).
      bool additive = op->op() == ADD || op->op() == SUB;
      if (additive) append_mandatory_space();
      else append_optional_space();
      switch (op->op()) {
        case ADD: append_string("+"); break;
        case SUB: append_string("-"); break;
        case MUL: append_string("*"); break;
        case DIV: append_string("/"); break;
        // Only the four arithmetic operators above are serialized in calc().
        case AND:
        case ASSIGN:
        case EQ:
        case GT:
        case GTE:
        case IESEQ:
        case LT:
        case LTE:
        case MOD:
        case NEQ:
        case OR:
        default: break;
      }
      if (additive) append_mandatory_space();
      else append_optional_space();

      bool pr = rcalc != nullptr && _parenthesizeCalculationRhs(op->op(), rcalc->op());
      pr |= op->op() == DIV && _parenthesizeCalculationRhsDiv(op->right());

      if (pr) append_string("(");
      parentheses_opened = pl;
      _writeCalculationValue(op->right());
      if (pr) append_string(")");

    }
    else if (auto val = dynamic_cast<Value*>(node)) {
      val->accept(this);
    }
    else {
      append_string("[NOSUP]");
    }

  }

  void Inspect::visitMixin(Mixin* mixin)
  {
    if (output_style() == SASS_STYLE_TO_CSS) {
      throw Exception::InvalidCssValue({}, *mixin);
    }
    add_open_mapping(mixin, false);
    append_string("get-mixin(");
    if (mixin->callable() != nullptr)
      renderQuotedString(mixin->callable()->name());
    else append_string("\"\"");
    append_string(")");
    add_close_mapping(mixin, false);
  }
  // Like dart-sass, a module is serialized with the default
  // namespace of its url (e.g. `get-module("math")`). It's
  // left out if the url doesn't have a valid default namespace.
  void Inspect::visitModuleRef(ModuleRef* value)
  {
    if (output_style() == SASS_STYLE_TO_CSS) {
      throw Exception::InvalidCssValue({}, *value);
    }
    sass::string_view ns;
    if (Module* module = value->module()) {
      const sass::string& url(module->url);
      size_t sep = url.find_last_of("/\\:");
      ns = sass::string_view(url).substr(sep == NPOS ? 0 : sep + 1);
      if (!ns.empty() && ns[0] == $_) ns.remove_prefix(1);
      size_t dot = ns.find($dot);
      if (dot != NPOS) ns.remove_suffix(ns.size() - dot);
    }
    // Check if it's a valid (unescaped) identifier
    size_t i = 0;
    if (i < ns.size() && ns[i] == $minus) i++;
    if (i < ns.size() && ns[i] == $minus) i++;
    else if (i >= ns.size() || !isNameStart((uint8_t)ns[i])) ns = sass::string_view();
    for (; i < ns.size(); i++) {
      if (!isName((uint8_t)ns[i])) {
        ns = sass::string_view(); break;
      }
    }
    add_open_mapping(value, false);
    append_string("get-module(");
    if (!ns.empty()) {
      append_char('"');
      append_string(ns);
      append_char('"');
    }
    append_string(")");
    add_close_mapping(value, false);
  }

  void Inspect::visitCalcOperation(CalcOperation* op)
  {
    //if (output_style() == SASS_STYLE_TO_CSS) return;
    append_token(op->left()->toString(), op->left());
    if (op->op() == ADD) append_string(" + ");
    else if (op->op() == SUB) append_string(" - ");
    else if (op->op() == MUL) append_string(" * ");
    else if (op->op() == DIV) append_string(" / ");
    append_token(op->right()->toString(), op->right());
  }

  void Inspect::write_channel(tl::optional<double> value, const char* unit)
  {
    // write space/lf
    flush_schedules();
    if (!value.has_value()) {
      write_string("none");
    }
    else if (std::isfinite(value.value())) {
      write_number(value.value());
      if (unit != nullptr) {
        write_string(unit);
      }
    }
    else {
      visitNumber(value.value(), unit);
      // write_string(PrintChannel(value.value(), outopt));
      // if (unit != nullptr) write_string(unit);
    }
  }

  void Inspect::visitNumber(double value, const char* unit)
  {

    if (std::isnan(value)) {
      append_string("calc(NaN");
      if (unit != nullptr) {
        append_string(" * 1");
        append_string(unit);
      }
      append_string(")");
      return;
    }

    if (std::isinf(value)) {
      append_string("calc(");
      if (value < 0) {
        append_string("-infinity");
      }
      else {
        append_string("infinity");
      }
      if (unit != nullptr) {
        append_string(" * 1");
        append_string(unit);
      }
      append_string(")");
      return;
    }

    sass::string res = PrintNumber(value, outopt);

    // if (true)
    // {
    //   size_t iL = value->numerators.size();
    //   size_t nL = value->denominators.size();
    //   if (iL != 0) res += value->numerators[0];
    //   for (size_t i = 1; i < iL; i += 1) {
    //     res += " * 1";
    //     res += value->numerators[i];
    //   }
    //   for (size_t i = 0; i < nL; i += 1) {
    //     res += " / 1";
    //     res += value->denominators[i];
    //   }
    // }
    // else {
    //   res += value->unit();
    // }

    // if (value->isValidCssUnit()) {
    //   // output the final token
    //   append_token(res, value);
    // }
    // else {
    //   append_string("calc(");
    //   append_token(res, value);
    //   append_string(")");
    // }

    write_string(res);
    if (unit != nullptr) {
      write_string(unit);
    }

  }

  // Returns whether the given [unit], when serialized without escapes,
  // would be parsable as a numeric exponent (like dart-sass).
  static bool isUnitAmbiguousWithExponent(const sass::string& unit)
  {
    if (unit.size() < 2) return false;
    if (unit[0] != 'e' && unit[0] != 'E') return false;
    size_t next = 1;
    if (unit[1] == '-') {
      if (unit.size() == 2) return false;
      next = 2;
    }
    return unit[next] >= '0' && unit[next] <= '9';
  }

  void Inspect::visitNumber(Number* value)
  {
    if (value->lhsAsSlash() && value->rhsAsSlash()) {
      visitNumber(value->lhsAsSlash());
      append_string("/");
      visitNumber(value->rhsAsSlash());
      return;
    }
    // Like dart-sass, non-finite numbers and numbers with complex
    // units are written as calculations (valid CSS since 1.96).
    if (std::isnan(value->value()) || std::isinf(value->value())) {
      append_string("calc(");
      if (std::isnan(value->value())) append_string(value->value() < 0 ? "-NaN" : "NaN");
      else append_string(value->value() < 0 ? "-infinity" : "infinity");
      _writeCalcUnits(value, 0);
      append_string(")");
      return;
    }
    sass::string res = inspect ? formatInspectionNumber(value->value())
                               : PrintNumber(value->value(), outopt);
    if (value->isValidCssUnit() && value->numerators.size() == 1 &&
      isUnitAmbiguousWithExponent(value->numerators[0])) {
      // Like dart-sass, escape a unit that could be parsed as an exponent
      res += "\\65 "; res += value->numerators[0].substr(1);
    }
    else if (!value->numerators.empty()) res += value->numerators[0];
    if (value->isValidCssUnit()) {
      // output the final token
      append_token(res, value);
    }
    else {
      append_string("calc(");
      append_token(res, value);
      _writeCalcUnits(value, value->numerators.empty() ? 0 : 1);
      append_string(")");
    }
  }

  void Inspect::visitString(String* value)
  {
    add_open_mapping(value, true);
    if (quotes && value->hasQuotes()) {
      renderQuotedString(value->value());
    }
    else {
      renderUnquotedString(value->value());
    }
    add_close_mapping(value, true);
  }




















}
