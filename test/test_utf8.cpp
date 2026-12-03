#include "../src/utf8/checked.h"
#include "../src/utf8/unchecked.h"

#include <cassert>
#include <iterator>
#include <string>

int main()
{
  TEST_BEGIN();
  TEST_CASE("checked and unchecked UTF-8 reverse traversal", [] {
    const std::string text = "a\xC3\xA9\xF0\x9F\x98\x80";
    auto checked = text.end();
    utf8::advance(checked, -2, text.begin());
    assert(utf8::next(checked, text.end()) == 0xE9);
    auto unchecked = text.end();
    utf8::unchecked::advance(unchecked, -2);
    assert(utf8::unchecked::next(unchecked) == 0xE9);
  });
  TEST_CASE("checked and unchecked invalid-sequence replacement", [] {
    const std::string truncated = "a\xE2\x82";
    std::string repaired;
    utf8::replace_invalid(truncated.begin(), truncated.end(), std::back_inserter(repaired));
    assert(repaired == "a\xEF\xBF\xBD");
    repaired.clear();
    utf8::unchecked::replace_invalid(truncated.begin(), truncated.end(), std::back_inserter(repaired));
    assert(repaired == "a\xEF\xBF\xBD");
  });
  TEST_CASE("invalid UTF-8 traversal preserves its iterator", [] {
    const std::string truncated = "a\xE2\x82";
    auto invalid = truncated.begin() + 1;
    bool threw = false;
    try { utf8::next(invalid, truncated.end()); }
    catch (const utf8::exception&) { threw = true; }
    assert(threw);
    assert(invalid == truncated.begin() + 1);
  });
  return TEST_END();
}
