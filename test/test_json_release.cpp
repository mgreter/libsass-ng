#ifndef NDEBUG
#define NDEBUG
#endif
#include "../src/json.cpp"
#include "test.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

void check_encoding(const char* input, const char* expected)
{
  char* encoded = json_encode_string(input);
  const bool matched = encoded && std::strcmp(encoded, expected) == 0 && json_validate(encoded);
  if (!matched)
    std::fprintf(stderr, "Release JSON encoding mismatch: expected %s, got %s\n",
      expected, encoded ? encoded : "(null)");
  std::free(encoded);
  TEST_REQUIRE(matched, "release JSON encoding differs from its expected value");
}

}

int main()
{
  TEST_BEGIN();
  TEST_CASE("release JSON escapes quotes and controls", [] {
    check_encoding("plain", "\"plain\"");
    check_encoding("a\n\t\"\\", "\"a\\n\\t\\\"\\\\\"");
  });
  TEST_CASE("release JSON preserves valid Unicode", [] {
    check_encoding("\xc3\xa4\xf0\x9f\x98\x80", "\"\xc3\xa4\xf0\x9f\x98\x80\"");
  });
  TEST_CASE("release JSON replaces malformed UTF-8", [] {
    check_encoding("\x80", "\"\xef\xbf\xbd\"");
    check_encoding("\xc3", "\"\xef\xbf\xbd\"");
    check_encoding("\xc0\xaf", "\"\xef\xbf\xbd\xef\xbf\xbd\"");
    check_encoding("\xed\xa0\x80", "\"\xef\xbf\xbd\xef\xbf\xbd\xef\xbf\xbd\"");
    check_encoding("before\xff-after", "\"before\xef\xbf\xbd-after\"");
  });
  std::puts("Release JSON invalid-UTF-8 recovery passed");
  return TEST_END();
}
