#include "../src/capi_sass.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

static std::uint64_t bits(double value)
{
  std::uint64_t result;
  std::memcpy(&result, &value, sizeof result);
  return result;
}

int main()
{
  TEST_BEGIN();
#if (defined(__MINGW32__) && defined(_UCRT)) || defined(_MSC_VER)
  TEST_CASE("platform trigonometric reference bits", [] {
    assert(bits(sass::sin(-5589671069.75615)) == UINT64_C(0xbfae651bfff5b8a7));
    assert(bits(sass::cos(-5589671069.75615)) == UINT64_C(0x3feff18d530a781a));
    assert(bits(sass::atan2(0.10402144584804773, 0.5157082695513964)) == UINT64_C(0x3fc979fde41ee0f4));
  });
#else
  TEST_CASE_SKIP("platform trigonometric reference bits", [] {});
#endif
  TEST_CASE("trigonometric signed-zero and non-finite behavior", [] {
    assert(std::signbit(sass::sin(-0.0)));
    assert(sass::cos(-0.0) == 1.0);
    assert(std::signbit(sass::atan2(-0.0, 1.0)));
    assert(sass::atan2(0.0, -1.0) > 3.0);
    assert(sass::atan2(-0.0, -1.0) < -3.0);
    assert(std::isnan(sass::sin(std::numeric_limits<double>::infinity())));
    assert(std::isnan(sass::cos(std::numeric_limits<double>::infinity())));
    assert(std::isnan(sass::atan2(std::numeric_limits<double>::quiet_NaN(), 1.0)));
  });
  return TEST_END();
}
