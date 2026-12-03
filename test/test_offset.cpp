#include "../src/source_offset.hpp"
#include "assert.hpp"

#include <iostream>

using namespace Sass;

bool testOffsetConstruction() {
  const char* text = "ABC\nDEFGHIJKLMNOPQRSTUVW\nXYZ";
  ASSERT_TRUE(Offset(text, text + 8) == Offset::init(1, 4));
  ASSERT_TRUE(Offset(text) == Offset::init(2, 3));
  ASSERT_TRUE(Offset("ABC\r\nDE\rF\n") == Offset::init(3, 0));
  ASSERT_TRUE(Offset("\xc3\xa4\xf0\x9f\x98\x80") == Offset::init(0, 2));
  return true;
}

bool testOffsetArithmetic() {
  const Offset start = Offset::init(2, 4);
  const Offset sameLine = Offset::init(2, 9);
  const Offset laterLine = Offset::init(5, 3);
  ASSERT_TRUE(Offset::distance(start, sameLine) == Offset::init(0, 5));
  ASSERT_TRUE(start + Offset::distance(start, sameLine) == sameLine);
  ASSERT_TRUE(Offset::distance(start, laterLine) == Offset::init(3, 3));
  ASSERT_TRUE(start + Offset::distance(start, laterLine) == laterLine);
  ASSERT_TRUE(Offset::init(0, 3) * 4 == Offset::init(0, 12));
  ASSERT_TRUE(Offset::init(2, 3) * 4 == Offset::init(8, 3));
  return true;
}

int main(int argc, char **argv) {
  INIT_TEST_RESULTS;
  TEST(testOffsetConstruction);
  TEST(testOffsetArithmetic);
  REPORT_TEST_RESULTS;
}
