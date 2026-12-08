#include "../src/randomize.hpp"

#include <cassert>
#include <cstdlib>
#include <limits>

static int set_seed_environment()
{
#ifdef _WIN32
  return _putenv_s("SASS_HASH_SEED", "-1");
#else
  return setenv("SASS_HASH_SEED", "-1", 1);
#endif
}

int main()
{
  TEST_BEGIN();
  TEST_CASE("environment hash seed parses unsigned values", [] {
    assert(set_seed_environment() == 0);
    assert(Sass::getHashSeed() == (std::numeric_limits<uint32_t>::max)());
  });
  TEST_CASE("explicit hash seed replacement is cached", [] {
    const uint32_t replacement = 123;
    assert(Sass::getHashSeed(&replacement) == replacement);
    assert(Sass::getHashSeed() == replacement);
  });
  return TEST_END();
}
