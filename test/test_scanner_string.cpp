#include "../src/logger.hpp"
#include "../src/scanner_string.hpp"
#include "../src/sources.hpp"
#include <cassert>
#include <limits>
#include <type_traits>
#include <utility>

static_assert(std::is_copy_constructible<Sass::StringScanner>::value, "scanner snapshots can be copied");
static_assert(std::is_move_constructible<Sass::StringScanner>::value, "scanner snapshots can be moved");
static_assert(!std::is_copy_assignable<Sass::StringScanner>::value, "scanner logger cannot be rebound");
static_assert(!std::is_move_assignable<Sass::StringScanner>::value, "scanner logger cannot be rebound");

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
  testPeekOffsets();
  testScannerSnapshots();
  testPeekOutputOffsets();
  testBoundedPatterns();
}
