#include "../src/sources.hpp"
#include "assert.hpp"

#include <initializer_list>
#include <iostream>

namespace {

using namespace Sass;

class TestSourceString : public SourceString {
public:
  using SourceString::SourceString;
  using SourceString::countLines;
};

class TestSourceItpl : public SourceItpl {
public:
  using SourceItpl::SourceItpl;
  using SourceItpl::countLines;
};

template <typename Source>
bool checkLines(Source& source, std::initializer_list<const char*> expected) {
  ASSERT_NR_EQ(source.countLines(), expected.size());
  size_t line = 0;
  for (const char* text : expected) {
    ASSERT_STR_EQ(source.getLine(line), text);
    ++line;
  }
  return true;
}

bool testSourceLines() {
  TestSourceString basic("sass://", "Line A\nLine B\nLine C");
  ASSERT_TRUE(checkLines(basic, {"Line A", "Line B", "Line C"}));
  TestSourceString crlf("sass://", "Line A\r\nLine B\r\nLine C\r");
  ASSERT_TRUE(checkLines(crlf, {"Line A", "Line B", "Line C", ""}));
  TestSourceString empty("sass://", "\n\n");
  ASSERT_TRUE(checkLines(empty, {"", "", ""}));
  TestSourceString emptyCrLf("sass://", "\r\n\r\n\r");
  ASSERT_TRUE(checkLines(emptyCrLf, {"", "", "", ""}));
  TestSourceString trailing("sass://", "\n\n\n");
  ASSERT_TRUE(checkLines(trailing, {"", "", "", ""}));
  TestSourceString unicode("sass://", "Line A\n[a=b \xc3\xaf]\nLine C");
  ASSERT_TRUE(checkLines(unicode, {"Line A", "[a=b \xc3\xaf]", "Line C"}));
  return true;
}

bool testInterpolatedLines() {
  SourceDataObj parent(new SourceString("sass://", "Line A\nLine B\nLine C\nLine D\nLine E"));
  const SourceSpan insert(parent, Offset::init(1, 4), Offset::init(0, 0));
  TestSourceItpl basic(insert, "[ADD]");
  ASSERT_TRUE(checkLines(basic, {"Line A", "Line[ADD] B", "Line C", "Line D", "Line E"}));
  TestSourceItpl multi(insert, "[ADD]\n[ANOTHER]\n[MORE]");
  ASSERT_TRUE(checkLines(multi, {"Line A", "Line[ADD]", "[ANOTHER]", "[MORE] B", "Line C", "Line D", "Line E"}));
  const SourceSpan replace(parent, Offset::init(1, 1), Offset::init(1, 2));
  TestSourceItpl basicMulti(replace, "[ADD]");
  ASSERT_TRUE(checkLines(basicMulti, {"Line A", "L[ADD]ne C", "Line D", "Line E"}));
  const SourceSpan replaceMulti(parent, Offset::init(1, 4), Offset::init(1, 5));
  TestSourceItpl multiMulti(replaceMulti, "[ADD]\n[ANOTHER]\n[MORE]");
  ASSERT_TRUE(checkLines(multiMulti, {"Line A", "Line[ADD]", "[ANOTHER]", "[MORE]C", "Line D", "Line E"}));
  return true;
}

bool testInterpolatedUnicode() {
  SourceDataObj parent(new SourceString("sass://", "Line A\n[\xc3\xa4=\xc3\xb6 \xc3\xaf]\nLine C"));
  const SourceSpan first(parent, Offset::init(1, 1), Offset::init(0, 4));
  TestSourceItpl firstSource(first, "[ADD]");
  ASSERT_TRUE(checkLines(firstSource, {"Line A", "[[ADD]\xc3\xaf]", "Line C"}));
  const SourceSpan second(parent, Offset::init(1, 2), Offset::init(0, 3));
  TestSourceItpl secondSource(second, "[ADD]");
  ASSERT_TRUE(checkLines(secondSource, {"Line A", "[\xc3\xa4[ADD]\xc3\xaf]", "Line C"}));
  return true;
}

}  // namespace

int main()
{
  TEST_BEGIN();
  TEST_CASE("source line counting", [] {
    TEST_REQUIRE(testSourceLines(), "source line checks failed");
  });
  TEST_CASE("interpolated source lines", [] {
    TEST_REQUIRE(testInterpolatedLines(), "interpolated line checks failed");
  });
  TEST_CASE("interpolated Unicode source lines", [] {
    TEST_REQUIRE(testInterpolatedUnicode(), "Unicode line checks failed");
  });
  return TEST_END();
}
