#include "../src/character.hpp"

#include <cstdint>
#include <iostream>

int main()
{
  using namespace Sass::Character;
  for (int i = 0; i < 256; ++i) {
    const uint8_t byte = static_cast<uint8_t>(i);
    const int upper = i >= 'a' && i <= 'z' ? i - ('a' - 'A') : i;
    const int lower = i >= 'A' && i <= 'Z' ? i + ('a' - 'A') : i;
    if (toUpperCase(byte) != upper || toLowerCase(byte) != lower) {
      std::cerr << "case conversion failed for byte " << i << '\n';
      return 1;
    }
    for (int j = 0; j < 256; ++j) {
      const int other = j >= 'A' && j <= 'Z' ? j + ('a' - 'A') : j;
      if (characterEqualsIgnoreCase(byte, static_cast<uint8_t>(j)) != (lower == other)) {
        std::cerr << "case comparison failed for bytes " << i << ", " << j << '\n';
        return 1;
      }
    }
  }
  for (int i = 0; i < 16; ++i) {
    const uint8_t value = static_cast<uint8_t>(i);
    const char digit = i < 10 ? static_cast<char>('0' + i) : static_cast<char>('a' + i - 10);
    if (hexCharFor(value) != digit || asHex(static_cast<uint8_t>(digit)) != i) return 1;
    if (i >= 10 && asHex(static_cast<uint8_t>('A' + i - 10)) != i) return 1;
    if (i < 10 && decimalCharFor(value) != '0' + i) return 1;
  }
}
