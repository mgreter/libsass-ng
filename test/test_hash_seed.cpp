#include "../src/randomize.hpp"

#include <cassert>
#include <cstdlib>
#include <limits>

int main()
{
  TEST_BEGIN();
  TEST_CASE("environment hash seed parses unsigned values", [] {
#ifdef _WIN32
    const int result = _putenv_s("SASS_HASH_SEED", "-1");
#else
    const int result = setenv("SASS_HASH_SEED", "-1", 1);
#endif
    assert(result == 0);
    assert(Sass::getHashSeed() == (std::numeric_limits<uint32_t>::max)());
  });
  TEST_CASE("explicit hash seed replacement is cached", [] {
    const uint32_t replacement = 123;
    assert(Sass::getHashSeed(&replacement) == replacement);
    assert(Sass::getHashSeed() == replacement);
  });
  return TEST_END();
}
