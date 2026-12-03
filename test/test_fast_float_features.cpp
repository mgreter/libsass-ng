#include "../src/fast_float/fast_float.h"

#include <cassert>
#include <system_error>
#include <type_traits>

static_assert(fast_float::is_supported_float_type<float>(), "float must be supported");
static_assert(fast_float::is_supported_float_type<double>(), "double must be supported");
static_assert(!fast_float::is_supported_float_type<int>(), "integers are not floating-point types");

int main()
{
  TEST_BEGIN();
  TEST_CASE("floating-point parsing accepts valid prefixes", [] {
    const char number[] = "-1.25e2!";
    double value = 0;
    const auto parsed = fast_float::from_chars(number, number + sizeof(number) - 1, value);
    assert(parsed.ec == std::errc());
    assert(parsed.ptr == number + 7);
    assert(value == -125.0);
  });
  TEST_CASE("invalid floating-point input preserves destination", [] {
    const char invalid[] = "not-a-number";
    float unchanged = 42.0f;
    const auto failure = fast_float::from_chars(invalid, invalid + sizeof(invalid) - 1, unchanged);
    assert(failure.ec == std::errc::invalid_argument);
    assert(failure.ptr == invalid);
    assert(unchanged == 42.0f);
  });
  return TEST_END();
}
