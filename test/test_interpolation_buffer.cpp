#include "../src/interpolation.hpp"

#include <cassert>

int main()
{
  TEST_BEGIN();
  TEST_CASE("interpolation buffer preserves arbitrary bytes", [] {
    Sass::StringBuffer buffer;
    buffer.write(static_cast<unsigned char>(0xFF));
    assert(buffer.buffer.size() == 1);
    assert(static_cast<unsigned char>(buffer.buffer.front()) == 0xFF);
  });
  return TEST_END();
}
