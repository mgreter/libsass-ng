#include "../src/capi_sass.hpp"

#include <cassert>
#include <cmath>
#include <limits>

int main()
{
  TEST_BEGIN();
  TEST_CASE("pow finite values and negative exponents", [] {
    const double upper = 672749994932560100000.0;
    const double lower = std::nextafter(upper, -std::numeric_limits<double>::infinity());
    const double result = sass::pow(11.0, 20.0);
    // FreeBSD libm returns the adjacent lower double, as does Dart Sass on Node.
    assert(result == upper || result == lower);
    assert(sass::pow(0.3, -20.0) == 28679719907.924435);
    assert(sass::pow(-0.000000000001, -2.0) == 1000000000000000000000000.0);
    assert(sass::pow(1291441.0144450965, 3.0) == 2153891015549136384.0);
  });
  TEST_CASE("pow signed zero and non-finite values", [] {
    assert(sass::pow(-0.0, 0.5) == 0.0);
    assert(!std::signbit(sass::pow(-0.0, 0.5)));
    assert(std::isinf(sass::pow(0.0, -2.0)));
    assert(std::isnan(sass::pow(-2.0, 0.25)));
    const double nan = std::numeric_limits<double>::quiet_NaN();
    assert(sass::pow(nan, 0.0) == 1.0);
    assert(std::isnan(sass::pow(nan, 2.0)));
  });
  return TEST_END();
}
