#include "randomize.hpp"

#include <cassert>
#include <cstdlib>

static int set_seed_environment()
{
#ifdef _WIN32
  return _putenv_s("SASS_HASH_SEED", "0");
#else
  return setenv("SASS_HASH_SEED", "0", 1);
#endif
}

int main()
{
  TEST_BEGIN();
  TEST_CASE("zero environment seed selects the nonzero fallback", [] {
    assert(set_seed_environment() == 0);
    assert(Sass::getHashSeed() == UINT32_C(0x9e3779b9));
  });
  TEST_CASE("explicit hash seed replacement is cached", [] {
    const uint32_t replacement = 321;
    assert(Sass::getHashSeed(&replacement) == replacement);
    assert(Sass::getHashSeed() == replacement);
  });
  return TEST_END();
}
