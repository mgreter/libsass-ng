#include "../src/debugger.hpp"

#include <cassert>
#include <limits>

int main()
{
  TEST_BEGIN();
  TEST_CASE("hexadecimal formatting of size values", [] {
    assert(longToHex(std::size_t(0)) == "0");
    assert(longToHex(std::size_t(255)) == "ff");
    assert(longToHex((std::numeric_limits<std::size_t>::max)()).size() == 2 * sizeof(std::size_t));
    assert(longToHex(static_cast<unsigned long>(0x1234)) == "1234");
  });
  return TEST_END();
}
