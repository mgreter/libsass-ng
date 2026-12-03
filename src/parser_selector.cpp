/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
/* Implementations are mostly a direct code-port from dart-sass.             */
/*****************************************************************************/
#include "parser_selector.hpp"
#include "compiler.hpp"

#include "charcode.hpp"
#include "character.hpp"
#include "ast_selectors.hpp"
#include "scanner_string.hpp"

namespace Sass {

  // Import some namespaces
  using namespace Charcode;
  using namespace Character;

  // Parse content into selector list
  // Throws if not everything is consumed
  SelectorList* SelectorParser::parseSelectorList()
  {
    SelectorListObj selector(readSelectorList());
    if (!scanner.isDone()) {
      error("expected selector.",
        scanner.rawSpan());
    }
    return selector.detach();
  }
  // EO parseSelectorList

  // Parse content into compound selector
  // Throws if not everything is consumed
  CompoundSelector* SelectorParser::parseCompoundSelector()
  {
    CompoundSelectorObj compound(readCompoundSelector());
    if (!scanner.isDone()) {
      error("expected selector.",
        scanner.rawSpan());
    }
    return compound.detach();
  }
  // EO parseCompoundSelector

  // Parse content into simple selector
  // Throws if not everything is consumed
  SimpleSelector* SelectorParser::parseSimpleSelector()
  {
    SimpleSelectorObj simple(readSimpleSelector(allowParent));
    if (!scanner.isDone()) {
      error("unexpected token.",
        scanner.relevantSpan());
    }
    return simple.detach();
  }
  // EO parseSimpleSelector

  // Consumes a selector list.
  SelectorList* SelectorParser::readSelectorList()
  {
    NESTING_GUARD(recursion);
    Offset start(scanner.offset);
    // const char* previousLine = scanner.position;
    size_t previousLine = scanner.offset.getRawLine();
    ComplexSelectors items;
    items.emplace_back(readComplexSelector(start));

    scanWhitespace();
    while (scanner.scanChar($comma)) {
      scanWhitespace();
      start = scanner.offset;
      uint8_t next = scanner.peekChar();
      if (next == $comma) continue;
      if (scanner.isDone()) break;

      // bool lineBreak = scanner.hasLineBreak(previousLine); // ToDo
      bool lineBreak = scanner.offset.getRawLine() != previousLine;
      if (lineBreak) previousLine = scanner.offset.getRawLine();
      //bool lineBreak = scanner.position != previousLine;
      //if (lineBreak) previousLine = scanner.position;
      // std::cerr << "With line break " << lineBreak << "\n";
      auto sel = readComplexSelector(start, lineBreak);
      items.emplace_back(sel);
    }

    return SASS_MEMORY_NEW(SelectorList,
      scanner.relevantSpanFrom(start), std::move(items));
  }
  // EO readSelectorList

  // Consumes a complex selector.
  ComplexSelector* SelectorParser::readComplexSelector(Offset start, bool lineBreak)
  {

    //std::cerr << " complex selector " << scanner.position << "\n";

    uint8_t next;

    // Offset start(scanner.offset);
    Offset offset(scanner.offset);
    Offset pcomb(scanner.offset);
    // CplxSelComponentVector complex;

    CompoundSelectorObj lastCompound;
    CplxSelComponentObj lastComponent;

    CplxSelComponentVector components;
    SelectorCombinatorVector combinators;
    SelectorCombinatorVector prefixes;

    while (true) {
      const char* beforeWhitespace = scanner.position;
      scanWhitespace();
      bool consumedWhitespace = scanner.position != beforeWhitespace;

      // Offset before(scanner.offset);
      bool hasIdentifier = false;
      if (!scanner.peekChar(next)) {
        goto endOfLoop;
      }
      switch (next) {
      case $plus:
        pcomb = scanner.offset;
        scanner.readChar();
        combinators.emplace_back(SASS_MEMORY_NEW(SelectorCombinator,
          scanner.rawSpanFrom(pcomb), SelectorPrefix::SIBLING));
        break;

      case $gt:
        pcomb = scanner.offset;
        scanner.readChar();
        combinators.emplace_back(SASS_MEMORY_NEW(SelectorCombinator,
          scanner.rawSpanFrom(pcomb), SelectorPrefix::CHILD));
        break;

      case $tilde:
        pcomb = scanner.offset;
        scanner.readChar();
        combinators.emplace_back(SASS_MEMORY_NEW(SelectorCombinator,
          scanner.rawSpanFrom(pcomb), SelectorPrefix::FOLLOWING));
        break;

      // Found a component?
      case $lbracket:
      case $dot:
      case $hash:
      case $percent:
      case $colon:
      case $ampersand:
      case $asterisk:
      case $pipe:
        hasIdentifier = true;
        SASS_FALLTHROUGH;
      default:
        if (hasIdentifier || lookingAtIdentifier())
        {
          // Like dart-sass (1.100), adjacent compounds are deprecated
          CompoundSelectorObj previous = lastCompound;
          bool adjacent = previous != nullptr && combinators.empty() && !consumedWhitespace;
          if (lastCompound != nullptr) {
            components.push_back(SASS_MEMORY_NEW(CplxSelComponent,
              scanner.rawSpanFrom(offset), // from inner offset
              std::move(combinators), // add postfix combinators
              lastCompound)); // use previously parsed compound
          }
          else if (!combinators.empty()) {
            prefixes = std::move(combinators);
            offset = scanner.offset; // reset
          }
          CompoundSelectorObj nextCompound = readCompoundSelector();
          if (adjacent) {
            sass::string suggestion(previous->inspect() + " " + nextCompound->inspect());
            compiler.addDeprecation(SourceSpan::delta(previous->pstate(), nextCompound->pstate()),
              Logger::WARN_ADJACENT_COMPOUNDS, [suggestion]() {
                return "Adjacent compound selectors must be separated by whitespace. "
                  "This will be an error in LibSass 5.0.0. Suggestion:\n\n"
                  + suggestion + "\n\nMore info: https://sass-lang.com/d/adjacent-compounds";
              });
          }
          lastCompound = nextCompound;
          combinators.clear(); // restart them
          if (scanner.peekChar() == $ampersand && !plainCss) {
            error(
              "\"&\" may only used at the beginning of a compound selector.",
              scanner.rawSpan());
          }
        }
        else {
          goto endOfLoop;
        }
        hasIdentifier = false;
        break;

      }
    }

  endOfLoop:

    if (!combinators.empty() && plainCss) {
      error(
        "expected selector.",
        scanner.rawSpan());
    }
    else if (lastCompound != nullptr) {
      components.push_back(SASS_MEMORY_NEW(CplxSelComponent,
        scanner.rawSpanFrom(offset), // from inner offset
        std::move(combinators), // add postfix combinators
        lastCompound)); // use previously parsed compound
    }
    else if (!combinators.empty()) {
      prefixes = std::move(combinators);
    }
    else if (components.empty()) {
      error("expected selector.",
        scanner.rawSpan());
    }

    ComplexSelector* selector = SASS_MEMORY_NEW(ComplexSelector,
      scanner.relevantSpanFrom(start),
      std::move(prefixes),
      std::move(components));
    selector->hasPreLineFeed(lineBreak);
    selector->hasLineBreak(lineBreak);

    // std::cerr << "parsing " << scanner.startpos << "\n";
    // std::cerr << "parsed result => " << selector->inspect() << "\n";

    // debug_ast(selector);

    return selector;

  }
  // EO readComplexSelector

  // Consumes a compound selector.
  CompoundSelector* SelectorParser::readCompoundSelector()
  {
/*
    // Note: libsass uses a flag on the compound selector to
    // signal that it contains a real parent reference.
    // dart-sass uses ParentSelector with a suffix.
    Offset start(scanner.offset);
    CompoundSelectorObj compound = SASS_MEMORY_NEW(CompoundSelector,
      scanner.relevantSpan());

    SimpleSelectorObj simple = readSimpleSelector(allowParent);
    if (!simple.isNull()) compound->append(simple);

    while (isSimpleSelectorStart(scanner.peekChar(), plainCss)) {
      SimpleSelectorObj simple = readSimpleSelector(plainCss);
      if (!simple.isNull()) compound->append(simple);
    }
    */
    // Note: libsass uses a flag on the compound selector to
    // signal that it contains a real parent reference.
    // dart-sass uses ParentSelector with a suffix.
    Offset start(scanner.offset);
    CompoundSelectorObj compound = SASS_MEMORY_NEW(CompoundSelector,
      scanner.relevantSpan());

    if (!plainCss && scanner.scanChar($ampersand)) {
      // scanner.readChar();
  if (!allowParent) {
        error(
          "Parent selectors aren't allowed here.",
          scanner.rawSpanFrom(start));
      }
      compound->withExplicitParent(true);
      if (lookingAtIdentifierBody()) {
        Offset before(scanner.offset);
        sass::string body(identifierBody());
        SimpleSelectorObj simple = SASS_MEMORY_NEW(TypeSelector,
          scanner.rawSpanFrom(before), std::move(body), "", false);
        if (!simple.isNull()) compound->append(simple);
      }
    }
    else {
      SimpleSelectorObj simple = readSimpleSelector(false);
      if (!simple.isNull()) compound->append(simple);
    }

    while (isSimpleSelectorStart(scanner.peekChar(), plainCss)) {
      SimpleSelectorObj simple = readSimpleSelector(plainCss);
      if (!simple.isNull()) compound->append(simple);
    }



    compound->pstate(scanner.rawSpanFrom(start));
    return compound.detach();

  }
  // EO readCompoundSelector

  // Consumes a simple selector.
  SimpleSelector* SelectorParser::readSimpleSelector(bool parentAllowed)
  {

    Offset start(scanner.offset);
    uint8_t next = scanner.peekChar();
    if (next == $lbracket) {
      return readAttributeSelector();
    }
    else if (next == $dot) {
      return readClassSelector();
    }
    else if (next == $hash) {
      return readIdSelector();
    }
    else if (next == $percent)
    {
      PlaceholderSelectorObj selector(readPlaceholderSelector());
      if (plainCss) {
        error("Placeholder selectors aren't allowed in plain CSS.",
          scanner.rawSpanFrom(start));
      }
      return selector.detach();
    }
    else if (next == $colon) {
      return readPseudoSelector();
    }
    else if (next == $ampersand)
    {
      if (plainCss) {
        return readCssParentSelector();
      }
      else {
        // readParentSelector logic is in readCompoundSelector
        scanner.readChar();
        // scanWhitespace(true);
      if (!parentAllowed) {
        error(
          "Parent selectors aren't allowed here.",
          scanner.rawSpanFrom(start));
      }
      return {};
    }
    }
    else {
      return readTypeOrUniversalSelector();
    }

  }
  // EO readSimpleSelector

  // Consumes an attribute selector.
  AttributeSelector* SelectorParser::readAttributeSelector()
  {

    scanner.expectChar($lbracket);

    scanWhitespace(true);
    Offset start(scanner.offset);
    struct QualifiedName name(readAttributeName());
    SourceSpan span(scanner.relevantSpanFrom(start));
    scanWhitespace(true);

    if (scanner.scanChar($rbracket)) {
      return SASS_MEMORY_NEW(AttributeSelector,
        span, std::move(name));
    }

    sass::string op(readAttributeOperator());

    scanWhitespace(true);

    bool isIdent = true;
    sass::string value;
    uint8_t next = scanner.peekChar();
    // Check if we are looking at an unquoted text
    if (next != $quote && next != $apos) {
      value = readIdentifier();
    }
    else {
      value = string();
      // Like dart-sass, it must parse to the same identifier (so a value
      // with a backslash, which would start an escape, must stay quoted)
      isIdent = value.find('\\') == sass::string::npos && isIdentifier(value); // 1%
    }

    scanWhitespace(true);
    uint8_t modifier = 0;
    if (isAlphabetic(scanner.peekChar())) {
      modifier = scanner.readChar();
      scanWhitespace(true);
    }

    span = scanner.relevantSpanFrom(start);

    scanner.expectChar($rbracket);

    return SASS_MEMORY_NEW(AttributeSelector, span,
      std::move(name), std::move(op),
      std::move(value), isIdent,
      static_cast<char>(modifier));

  }
  // EO readAttributeSelector

  // Consumes an attribute name.
  struct QualifiedName SelectorParser::readAttributeName()
  {

    if (scanner.scanChar($asterisk)) {
      scanner.expectChar($pipe);
      return { readIdentifier(), "*", true };
    }

    if (scanner.scanChar($pipe)) {
      return { readIdentifier(), "", true };
    }

    sass::string nameOrNamespace = readIdentifier();
    if (scanner.peekChar() != $pipe || scanner.peekChar(1) == $equal) {
      return { std::move(nameOrNamespace), "", false };
    }

    scanner.readChar();
    return { readIdentifier(), std::move(nameOrNamespace), true };

  }
  // EO readAttributeName

  // Consumes an attribute operator.
  sass::string SelectorParser::readAttributeOperator()
  {
    Offset start(scanner.offset);
    switch (scanner.readChar()) {
    case $equal:
      return "="; // AttributeOperator.equal;

    case $tilde:
      scanner.expectChar($equal);
      return "~="; // AttributeOperator.include;

    case $pipe:
      scanner.expectChar($equal);
      return "|="; // AttributeOperator.dash;

    case $caret:
      scanner.expectChar($equal);
      return "^="; // AttributeOperator.prefix;

    case $dollar:
      scanner.expectChar($equal);
      return "$="; // AttributeOperator.suffix;

    case $asterisk:
      scanner.expectChar($equal);
      return "*="; // AttributeOperator.substring;

    default:
      error("Expected \"]\".",
        scanner.rawSpanFrom(start));
    }
  }
  // EO readAttributeOperator

  // Consumes a class operator.
  ClassSelector* SelectorParser::readClassSelector()
  {
    Offset start(scanner.offset);
    scanner.expectChar($dot);
    sass::string name = readIdentifier(false, $dot);
    return SASS_MEMORY_NEW(ClassSelector,
      scanner.rawSpanFrom(start), std::move(name));
  }
  // EO readClassSelector

  // Consumes an in operator.
  IDSelector* SelectorParser::readIdSelector()
  {
    Offset start(scanner.offset);
    scanner.expectChar($hash);
    sass::string name = readIdentifier(false, $hash);
    return SASS_MEMORY_NEW(IDSelector,
      scanner.rawSpanFrom(start), std::move(name));
  }
  // EO readIdSelector

  // Consumes a placeholder operator.
  PlaceholderSelector* SelectorParser::readPlaceholderSelector()
  {
    Offset start(scanner.offset);
    scanner.expectChar($percent);
    sass::string name = readIdentifier(false, $percent);
    return SASS_MEMORY_NEW(PlaceholderSelector,
      scanner.rawSpanFrom(start), std::move(name));
  }
  // EO readPlaceholderSelector

  // Consumes a pseudo operator.
  PseudoSelector* SelectorParser::readPseudoSelector()
  {
    Offset start(scanner.offset);
    scanner.expectChar($colon);
    bool element = scanner.scanChar($colon);
    sass::string name = readIdentifier();

    if (!scanner.scanChar($lparen)) {
      return SASS_MEMORY_NEW(PseudoSelector,
        scanner.rawSpanFrom(start), std::move(name), element);
    }
    scanWhitespace(true);

    sass::string_view unvendored = StringUtils::unvendorView(name);

    sass::string argument;
    // Offset beforeArgument(scanner.offset);
    SelectorListObj selector = SASS_MEMORY_NEW(SelectorList, scanner.relevantSpan());
    if (element) {
      if (isSelectorPseudoElement(unvendored)) {
        selector = readSelectorList();
        for (const auto& complex : selector->elements()) {
          complex->chroots(true);
        }
      }
      else {
        argument = declarationValue(true);
      }
    }
    else if (isSelectorPseudoClass(unvendored)) {
      RAII_FLAG(allowParent, true);
      selector = readSelectorList();
      for (const auto& complex : selector->elements()) {
        complex->chroots(true);
      }
    }
    else if (unvendored == "nth-child" || unvendored == "nth-last-child") {
      argument = readAnPlusB();
      scanWhitespace(true);
      if (isWhitespace(scanner.peekChar(-1)) && scanner.peekChar() != $rparen) {
        expectIdentifier("of", "\"of\"");
        argument += " of";
        scanWhitespace(true);
        selector = readSelectorList();
      }
    }
    else {
      argument = declarationValue(true);
      StringUtils::makeRightTrimmed(argument);
    }
    scanner.expectChar($rparen);

    auto pseudo = SASS_MEMORY_NEW(PseudoSelector,
      scanner.rawSpanFrom(start),
      std::move(name), element != 0);
    if (!selector->empty()) pseudo->selector(selector);
    pseudo->hasEmptyArguments(selector->empty() && argument.empty());
    pseudo->argument(std::move(argument));
    return pseudo;

  }
  // EO readPlaceholderSelector

  // Consumes an `an+b` expression.
  sass::string SelectorParser::readAnPlusB()
  {

    StringBuffer buffer;
    uint8_t first, next, last;
    // Like dart-sass, even and odd may start with an escape
    bool escaped; uint32_t head = peekCharOrEscape(0, escaped);
    uint8_t lead = scanner.peekChar();
    if (escaped && (head == $e || head == $E || head == $o || head == $O)) lead = (uint8_t)head;
    switch (lead) {
    case $e:
    case $E:
      expectIdentifier("even", "\"even\"");
      return "even";

    case $o:
    case $O:
      expectIdentifier("odd", "\"odd\"");
      return "odd";

    case $plus:
    case $minus:
      buffer.write(scanner.readChar());
      break;
    }

    if (scanner.peekChar(first) && isDigit(first)) {
      while (isDigit(scanner.peekChar())) {
        buffer.write(scanner.readChar());
      }
      scanWhitespace(true);
      if (!scanIdentChar($n)) return buffer.buffer;
    }
    else {
      expectIdentChar($n);
    }
    buffer.write($n);
    scanWhitespace(true);

    scanner.peekChar(next);
    if (next != $plus && next != $minus) return buffer.buffer;
    buffer.write(scanner.readChar());
    scanWhitespace(true);

    if (!scanner.peekChar(last) || !isDigit(last)) {
      error("Expected a number.",
        scanner.rawSpan());
    }
    while (isDigit(scanner.peekChar())) {
      buffer.write(scanner.readChar());
    }
    return buffer.buffer;
  }
  // readAnPlusB

  // Consumes a type of universal (simple) selector.
  SimpleSelector* SelectorParser::readTypeOrUniversalSelector()
  {
    // Note: libsass has no explicit UniversalSelector,
    // we use a regular type selector with name == "*".
    Offset start(scanner.offset);
    uint8_t first = scanner.peekChar();
    if (first == $asterisk) {
      scanner.readChar();
      if (!scanner.scanChar($pipe)) {
        return SASS_MEMORY_NEW(TypeSelector,
          scanner.rawSpanFrom(start),
          "*", "", false);
      }
      if (scanner.scanChar($asterisk)) {
        return SASS_MEMORY_NEW(TypeSelector,
          scanner.rawSpanFrom(start),
          "*", "*", true);
      }
      else {
        return SASS_MEMORY_NEW(TypeSelector,
          scanner.rawSpanFrom(start),
          readIdentifier(), "*", true);
      }
    }
    else if (first == $pipe) {
      scanner.readChar();
      if (scanner.scanChar($asterisk)) {
        return SASS_MEMORY_NEW(TypeSelector,
          scanner.rawSpanFrom(start),
          "*", "", true);
      }
      else {
        return SASS_MEMORY_NEW(TypeSelector,
          scanner.rawSpanFrom(start),
          readIdentifier(), "", true);
      }
    }

    sass::string nameOrNamespace = readIdentifier();
    if (!scanner.scanChar($pipe)) {
      return SASS_MEMORY_NEW(TypeSelector,
        scanner.rawSpanFrom(start),
        std::move(nameOrNamespace),
        "", false);
    }
    else if (scanner.scanChar($asterisk)) {
      return SASS_MEMORY_NEW(TypeSelector,
        scanner.rawSpanFrom(start), "*",
        std::move(nameOrNamespace), true);
    }
    else {
      return SASS_MEMORY_NEW(TypeSelector,
        scanner.rawSpanFrom(start), readIdentifier(),
        std::move(nameOrNamespace), true);
    }

  }

  CssParentSelector* SelectorParser::readCssParentSelector()
  {
    Offset start(scanner.offset);
    scanner.expectChar($ampersand);
    if (lookingAtIdentifierBody()) {
      SourceSpan pstate(scanner.relevantSpanFrom(start));
      // Dart-sass seems to parse it anyway
      sass::string body(identifierBody());
      error("Parent selectors can't have suffixes in plain CSS.", pstate);
    }
    return SASS_MEMORY_NEW(CssParentSelector,
      scanner.relevantSpanFrom(start));
  }
  // EO readTypeOrUniversalSelector

}
