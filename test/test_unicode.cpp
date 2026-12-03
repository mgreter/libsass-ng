#include "../src/unicode.hpp"

#include <cassert>
#include <stdexcept>

int main()
{
  TEST_BEGIN();
  TEST_CASE("Unicode code-point counts and byte offsets", [] {
    const sass::string empty;
    assert(Sass::Unicode::codePointCount(empty) == 0);
    assert(Sass::Unicode::byteOffsetAtPosition(empty, 1) == 0);
    const sass::string embedded_null("a\0b", 3);
    assert(Sass::Unicode::codePointCount(embedded_null) == 3);
    assert(Sass::Unicode::codePointCount(embedded_null, 2) == 2);
    const sass::string text = "a\xC3\xA9\xF0\x9F\x98\x80";
    assert(Sass::Unicode::codePointCount(text) == 3);
    assert(Sass::Unicode::codePointCount(text, 0) == 0);
    assert(Sass::Unicode::codePointCount(text, 1) == 1);
    assert(Sass::Unicode::codePointCount(text, 3) == 2);
    assert(Sass::Unicode::codePointCount(text, text.size()) == 3);
    assert(Sass::Unicode::byteOffsetAtPosition(text, 0) == 0);
    assert(Sass::Unicode::byteOffsetAtPosition(text, 2) == 3);
    assert(Sass::Unicode::byteOffsetAtPosition(text, 99) == text.size());
  });
  TEST_CASE("Unicode rejects truncated, out-of-range, and invalid input", [] {
    const sass::string text = "a\xC3\xA9\xF0\x9F\x98\x80";
    bool truncated = false;
    try { Sass::Unicode::codePointCount(text, 2); }
    catch (const utf8::exception&) { truncated = true; }
    assert(truncated);
    bool out_of_range = false;
    try { Sass::Unicode::codePointCount(text, text.size() + 1); }
    catch (const std::out_of_range&) { out_of_range = true; }
    assert(out_of_range);
    const sass::string invalid = "\xFF";
    bool invalid_utf8 = false;
    try { Sass::Unicode::codePointCount(invalid); }
    catch (const utf8::exception&) { invalid_utf8 = true; }
    assert(invalid_utf8);
  });
  return TEST_END();
}
