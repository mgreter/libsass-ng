#include "randomize.hpp"

#include <cassert>
#include <cstdlib>

int main()
{
  TEST_BEGIN();
  TEST_CASE("zero environment seed selects the nonzero fallback", [] {
#ifdef _WIN32
    assert(_putenv_s("SASS_HASH_SEED", "0") == 0);
#else
    assert(setenv("SASS_HASH_SEED", "0", 1) == 0);
#endif
    assert(Sass::getHashSeed() == UINT32_C(0x9e3779b9));
  });
  TEST_CASE("explicit hash seed replacement is cached", [] {
    const uint32_t replacement = 321;
    assert(Sass::getHashSeed(&replacement) == replacement);
    assert(Sass::getHashSeed() == replacement);
  });
  return TEST_END();
}
