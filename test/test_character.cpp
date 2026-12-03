#include "../src/character.hpp"

#include <cstdint>
#include <iostream>

int main()
{
  using namespace Sass::Character;
  TEST_BEGIN();
  TEST_CASE("ASCII upper and lower conversion", [] {
    for (int i = 0; i < 256; ++i) {
      const uint8_t byte = static_cast<uint8_t>(i);
      const int upper = i >= 'a' && i <= 'z' ? i - ('a' - 'A') : i;
      const int lower = i >= 'A' && i <= 'Z' ? i + ('a' - 'A') : i;
      assert(toUpperCase(byte) == upper);
      assert(toLowerCase(byte) == lower);
    }
  });
  TEST_CASE("ASCII case-insensitive comparison", [] {
    for (int i = 0; i < 256; ++i) {
      const uint8_t byte = static_cast<uint8_t>(i);
      const int lower = i >= 'A' && i <= 'Z' ? i + ('a' - 'A') : i;
      for (int j = 0; j < 256; ++j) {
        const int other = j >= 'A' && j <= 'Z' ? j + ('a' - 'A') : j;
        assert(characterEqualsIgnoreCase(byte, static_cast<uint8_t>(j)) == (lower == other));
      }
    }
  });
  TEST_CASE("ASCII hex and decimal digit conversion", [] {
    for (int i = 0; i < 16; ++i) {
      const uint8_t value = static_cast<uint8_t>(i);
      const char digit = i < 10 ? static_cast<char>('0' + i) : static_cast<char>('a' + i - 10);
      assert(hexCharFor(value) == digit);
      assert(asHex(static_cast<uint8_t>(digit)) == i);
      if (i >= 10) assert(asHex(static_cast<uint8_t>('A' + i - 10)) == i);
      if (i < 10) assert(decimalCharFor(value) == '0' + i);
    }
  });
  return TEST_END();
}
