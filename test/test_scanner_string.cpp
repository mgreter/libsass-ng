#include "../src/logger.hpp"
#include "../src/scanner_string.hpp"
#include "../src/sources.hpp"
#include "../src/parser_at_root_query.hpp"
#include "../src/parser_keyframe_selector.hpp"
#include "../src/parser_media_query.hpp"
#include "../src/parser_selector.hpp"
#include "../src/parser_sass.hpp"
#include "../src/parser_css.hpp"
#include "../src/parser_expression.hpp"
#include <cassert>
#include <limits>
#include <type_traits>
#include <utility>

static_assert(std::is_copy_constructible<Sass::StringScanner>::value, "scanner snapshots can be copied");
static_assert(std::is_move_constructible<Sass::StringScanner>::value, "scanner snapshots can be moved");
static_assert(!std::is_copy_assignable<Sass::StringScanner>::value, "scanner logger cannot be rebound");
static_assert(!std::is_move_assignable<Sass::StringScanner>::value, "scanner logger cannot be rebound");

template <typename T>
void checkParserTraits()
{
  static_assert(std::is_copy_constructible<T>::value, "parser copy construction must remain available");
  static_assert(std::is_move_constructible<T>::value, "parser construction from rvalues must remain available");
  static_assert(!std::is_copy_assignable<T>::value, "parser context cannot be rebound");
  static_assert(!std::is_move_assignable<T>::value, "parser context cannot be rebound");
}

template void checkParserTraits<Sass::BaseParser>();
template void checkParserTraits<Sass::AtRootQueryParser>();
template void checkParserTraits<Sass::KeyframeSelectorParser>();
template void checkParserTraits<Sass::MediaQueryParser>();
template void checkParserTraits<Sass::SelectorParser>();
template void checkParserTraits<Sass::ScssParser>();
template void checkParserTraits<Sass::SassParser>();
template void checkParserTraits<Sass::CssParser>();
template void checkParserTraits<Sass::ExpressionParser>();

namespace {

using namespace Sass;

void testPeekOffsets()
{
  Logger logger;
  SourceDataObj source(new SourceFile(
    "scanner.scss", "scanner.scss", sass_copy_c_string("a b"), nullptr));
  StringScanner scanner(logger, source);
  assert(scanner.peekChar(-1) == 0);
  assert(scanner.peekChar(3) == 0);
  assert(scanner.peekChar(std::numeric_limits<std::ptrdiff_t>::min()) == 0);
  assert(scanner.peekChar(std::numeric_limits<std::ptrdiff_t>::max()) == 0);
  uint8_t byte = 'x';
  assert(scanner.peekForward(0) == 'a');
  assert(scanner.peekForward(2) == 'b');
  assert(scanner.peekForward(3) == 0);
  assert(scanner.peekForward((std::numeric_limits<size_t>::max)()) == 0);
  assert(!scanner.peekForward(byte, (std::numeric_limits<size_t>::max)()) && byte == 'x');

  scanner.readChar();
  scanner.readChar();
  assert(scanner.peekChar(-2) == 'a');
  assert(scanner.peekChar(-1) == ' ');
  assert(scanner.peekChar(0) == 'b');
  assert(scanner.peekChar(1) == 0);

  scanner.readChar();
  assert(scanner.peekChar(-3) == 'a');
  assert(scanner.peekChar(-1) == 'b');
  assert(scanner.peekChar(0) == 0);
  assert(scanner.peekChar(-4) == 0);
  assert(scanner.peekForward(0) == 0);
  assert(!scanner.peekForward(byte, 0) && byte == 'x');
}

void testScannerSnapshots()
{
  Logger logger;
  SourceDataObj source(new SourceFile(
    "scanner.scss", "scanner.scss", sass_copy_c_string("abc"), nullptr));
  StringScanner original(logger, source);
  assert(original.readChar() == 'a');
  StringScanner copy(original);
  StringScanner moved(std::move(copy));
  assert(moved.readChar() == 'b');
  assert(moved.peekChar() == 'c');
  assert(original.peekChar() == 'b');
}

void testPeekOutputOffsets()
{
  Logger logger;
  SourceDataObj source(new SourceFile(
    "scanner.scss", "scanner.scss", sass_copy_c_string("a b"), nullptr));
  StringScanner scanner(logger, source);
  uint8_t character = 'x';
  assert(!scanner.peekChar(character, -1));
  assert(character == 'x');
  assert(!scanner.peekChar(character, std::numeric_limits<std::ptrdiff_t>::min()));
  assert(!scanner.peekChar(character, std::numeric_limits<std::ptrdiff_t>::max()));
  assert(character == 'x');
  assert(scanner.peekChar(character, 2));
  assert(character == 'b');

  scanner.readChar();
  scanner.readChar();
  assert(scanner.peekChar(character, -1));
  assert(character == ' ');
  assert(!scanner.peekChar(character, 1));
  assert(character == ' ');

  scanner.readChar();
  assert(scanner.peekChar(character, -3));
  assert(character == 'a');
  assert(!scanner.peekChar(character, 0));
  assert(character == 'a');
}

void testUtf8BytesAndOffsets()
{
  Logger logger;
  const char* text = "\xC3\xA9\r\nX";
  SourceDataObj source(new SourceFile(
    "scanner.scss", "scanner.scss", sass_copy_c_string(text), nullptr));
  StringScanner scanner(logger, source);
  uint8_t byte = 0;
  assert(scanner.peekChar() == 0xC3);
  assert(scanner.peekChar(byte) && byte == 0xC3);
  assert(scanner.peekChar(byte, 1) && byte == 0xA9);
  assert(scanner.scanChar(0xC3));
  assert(scanner.readChar() == 0xA9);
  assert(scanner.offset.line == 0 && scanner.offset.column == 1);
  assert(scanner.scan("\r\n"));
  assert(scanner.offset.line == 1 && scanner.offset.column == 0);
  assert(scanner.readChar() == 'X');
  assert(scanner.offset.line == 1 && scanner.offset.column == 1);
  Offset whole(text, nullptr);
  Offset bounded(text, text + 5);
  Offset stringOffset{sass::string(text)};
  assert(whole.line == 1 && whole.column == 1);
  assert(bounded == whole && stringOffset == whole);
}

void testBoundedPatterns()
{
  Logger logger;
  SourceDataObj source(new SourceFile(
    "scanner.scss", "scanner.scss", sass_copy_c_string("abZ"), nullptr));
  StringScanner scanner(logger, source);
  const char raw[] = {'a', 'b', 'X'};
  assert(scanner.scan(sass::string_view(raw, 2)));
  assert(scanner.peekChar() == 'Z');
  assert(!scanner.matches("Z-too-long"));
  assert(!scanner.scan(sass::string("Z\0X", 3)));
  assert(scanner.scan(sass::string("Z")));
  assert(scanner.isDone());
  assert(!scanner.matches("Z"));
  assert(scanner.matches(sass::string_view()));
}

}

int main()
{
  TEST_BEGIN();
  TEST_RUN(testPeekOffsets());
  TEST_RUN(testScannerSnapshots());
  TEST_RUN(testPeekOutputOffsets());
  TEST_RUN(testUtf8BytesAndOffsets());
  TEST_RUN(testBoundedPatterns());
  return TEST_END();
}
