/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#ifndef SASS_PARSER_HPP
#define SASS_PARSER_HPP

// sass.hpp must go before all system headers
// to get the __EXTENSIONS__ fix on Solaris.
#include "capi_sass.hpp"

// Parser has a great chance for stack overflow
// To fix this once and for all we need a different approach
// http://lambda-the-ultimate.org/node/1599
// Basically we should not call into recursion, but rather
// return some continuation bit, of course we still need to
// add our ast nodes somewhere (instead of returning as now)

#include "interpolation.hpp"
#include "scanner_string.hpp"

namespace Sass {

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  class Parser
  {
  public:

    virtual ~Parser() {}
    Parser(const Parser&) = default;
    // Parser and scanner references stay bound to the original compiler context.
    Parser& operator=(const Parser&) = delete;

    // Compiler context
    Compiler& compiler;

    sass::vector<StylesheetObj> modules;

    // Alias into context
    WithConfig*& wconfig;

    // bool& hasWithConfig;

    // The scanner that scans through the text being parsed.
    StringScanner scanner;

  protected:

    // Value constructor
    Parser(
      Compiler& context,
      SourceDataObj source);

    friend class ExpressionParser;

    // Original source mappings. If defined, SourceSpans will
    // point to where the original source has come from. 
    // sass::vector<Mapping> srcmap;

    // The silent comment this parser encountered previously.
    SilentCommentObj lastSilentComment;

  protected:

    // Returns whether [text] is a valid CSS identifier.
    bool isIdentifier(sass::string text);

    // Consumes whitespace, including any comments.
    virtual void scanWhitespace(bool consumeNewlines)
    {
      do {
        scanWhitespaceWithoutComments(consumeNewlines);
      } while (scanComment());
    }

    void scanWhitespace()
    {
      scanWhitespace(false);
    }

    virtual void expectWhitespace(bool consumeNewlines = false)
    {
      if (scanner.isDone() || !(Character::isWhitespace(scanner.peekChar()) || scanComment())) {
        error("Expected whitespace.", scanner.rawSpan());
      }
      scanWhitespace(consumeNewlines);
    }

    // Consumes whitespace, but not comments.
    virtual void scanWhitespaceWithoutComments(bool consumeNewlines = false)
    {
      while (!scanner.isDone()) {
        const char* start = scanner.position;
        const char* end = start;
        while (end < scanner.endpos &&
          (*end == Charcode::$space || *end == Charcode::$tab)) {
          ++end;
        }
        scanner.position = end;
        scanner.offset.column += static_cast<uint32_t>(end - start);
        if (scanner.isDone() || !Character::isWhitespace(scanner.peekChar())) break;
        scanner.readChar();
      }
    }

    // Consumes spaces and tabs.
    inline void scanSpaces()
    {
      while (!scanner.isDone() && Character::isSpaceOrTab(scanner.peekChar())) {
        scanner.readChar();
      }
    }

    // Consumes and ignores a comment if possible.
    // Returns whether the comment was consumed.
    bool scanComment();

    // Consumes and ignores a loud (CSS-style) comment.
    virtual void scanLoudComment();

    // Consumes and ignores a silent (Sass-style) comment.
    virtual bool scanSilentComment();

    // Consumes a plain CSS identifier. If [unit] is `true`, this 
    // doesn't parse a `-` followed by a digit. This ensures that 
    // `1px-2px` parses as subtraction rather than the unit `px-2px`.
    // A nonzero [prefix] is included in the result without consuming source text.
    sass::string readIdentifier(bool unit = false, uint8_t prefix = 0);

    StringToken readIdentifierToken(bool unit = false);

    // Consumes a chunk of a plain CSS identifier after the name start.
    sass::string identifierBody();

    // Like [consumeIdentifierBody], but parses the body into the [text] buffer.
    void consumeIdentifierBody(StringBuffer& text, bool unit = false);

    // Consumes a plain CSS string. This returns the parsed contents of the 
    // string—that is, it doesn't include quotes and its escapes are resolved.
    sass::string string();

    // Consumes a natural number.
    // That is, a non - negative integer.
    // Doesn't support scientific notation.
    void naturalNumber();

    // Consumes tokens until it reaches a top-level `";"`, `")"`, `"]"`,
    // or `"}"` and returns their contents as a string. If [allowEmpty]
    // is `false` (the default), this requires at least one token.
    sass::string declarationValue(bool allowEmpty = false);

    // Consumes a `url()` token if possible, and returns `null` otherwise.
    sass::string tryUrl();

    // Consumes a Sass variable name, and returns
    // its name without the dollar sign.
    sass::string variableName();

    // Consumes an escape sequence and returns the text that defines it.
    // If [identifierStart] is true, this normalizes the escape sequence
    // as though it were at the beginning of an identifier.
    void escape(StringBuffer& buffer, bool identifierStart = false);

    // Consumes an escape sequence and returns the character it represents.
    uint32_t escapeCharacter();

    // Returns the character [offset] away from the current position without
    // consuming it. If this character begins an escape, returns its contents
    // instead of a literal backslash and sets [escaped] to true.
    uint32_t peekCharOrEscape(size_t offset, bool& escaped);

    // Returns whether the next character is an escaped `u` or `U`.
    bool isEscapedU() {
      bool escaped; uint32_t chr = peekCharOrEscape(0, escaped);
      return escaped && (chr == Charcode::$u || chr == Charcode::$U);
    }

    // Returns whether the character at [offset] is an escaped `i` or `I`.
    bool isEscapedI(size_t offset) {
      bool escaped; uint32_t chr = peekCharOrEscape(offset, escaped);
      return escaped && (chr == Charcode::$i || chr == Charcode::$I);
    }

    // Consumes one full UTF-8 encoded code point (the scanner
    // reads single bytes). Returns 0xFFFD for invalid sequences.
    uint32_t readCodePoint();

    // Consumes the next character if it matches [condition].
    // Returns whether or not the character was consumed.
    bool scanCharIf(bool (*condition)(uint8_t character));

    // Consumes the next character or escape sequence if it matches [expected].
    // Matching will be case-insensitive unless [caseSensitive] is true.
    bool scanIdentCharInsensitive(uint8_t letter);
    bool scanIdentCharSensitive(uint8_t letter);

    bool scanIdentChar(uint8_t letter, bool sensitive = false) {
      if (sensitive) return scanIdentCharSensitive(letter);
      else return scanIdentCharInsensitive(letter);
    }

    // Consumes the next character and asserts that
    // it's equal to [letter], ignoring ASCII case.
    void expectIdentCharInsensitive(uint8_t letter);
    void expectIdentCharSensitive(uint8_t letter);

    void expectIdentChar(uint8_t letter, bool sensitive = false) {
      if (sensitive) return expectIdentCharSensitive(letter);
      else return expectIdentCharInsensitive(letter);
    }

    // Returns whether the scanner is immediately before a number. This follows [the CSS algorithm].
    // [the CSS algorithm]: https://drafts.csswg.org/css-syntax-3/#starts-with-a-number
    bool lookingAtNumber() const;

    // Returns whether the scanner is immediately before a plain CSS identifier.
    // If [forward] is passed, this looks that many characters forward instead.
    // This is based on [the CSS algorithm][], but it assumes all backslashes start escapes.
    // [the CSS algorithm]: https://drafts.csswg.org/css-syntax-3/#would-start-an-identifier
    bool lookingAtIdentifier(size_t forward = 0) const;

    // Returns whether the scanner is immediately before a sequence
    // of characters that could be part of a plain CSS identifier body.
    bool lookingAtIdentifierBody() const;

    // Consumes an identifier if its name exactly matches [text].
    bool scanIdentifier(const char* text, bool sensitive = false);
    bool scanIdentifier(const sass::string& text, bool sensitive = false);

    // ToDo: make template to ignore return type
    template <typename T, typename X>
    sass::string rawText(T(X::* consumer)())
    {
      const char* start = scanner.position;
      // We need to clean up after ourself
      // This has a chance to leak memory!
      (static_cast<X*>(this)->*consumer)();
      return scanner.substring(start);
    }

    // Consumes an identifier and asserts that its name exactly matches [text].
    void expectIdentifier(const char* text, const sass::string& name, bool sensitive = false);

    // Throws an error associated with [span].
    [[noreturn]] void error(const sass::string& message, const SourceSpan& pstate /*, FileSpan span */);

  };

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

}

#endif
