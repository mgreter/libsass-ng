#include "randomize.hpp"

#include <cassert>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

#if defined(TEST_HASH_ENTROPY_FAILURE) && defined(__GLIBCXX__)
static unsigned failures = 0;

extern "C" unsigned int __wrap__ZNSt13random_device9_M_getvalEv(void*)
{
  ++failures;
  throw std::runtime_error("entropy provider unavailable");
}
#endif

int main()
{
#if defined(TEST_HASH_ENTROPY_FAILURE) && defined(__GLIBCXX__)
  TEST_BEGIN();
  TEST_CASE("entropy failure chooses and caches a fallback seed", [] {
#ifdef _WIN32
    assert(_putenv_s("SASS_HASH_SEED", "") == 0);
#else
    assert(unsetenv("SASS_HASH_SEED") == 0);
#endif
    const uint32_t seed = Sass::getHashSeed();
    assert(failures == 1);
    assert(seed != 0);
    assert(Sass::getHashSeed() == seed);
    assert(failures == 1);
    const uint32_t replacement = 321;
    assert(Sass::getHashSeed(&replacement) == replacement);
    assert(Sass::getHashSeed() == replacement);
  });
  return TEST_END();
#else
  std::cerr << "SKIP entropy provider failure: GNU libstdc++ wrapping unavailable\n";
  return 77;
#endif
}
