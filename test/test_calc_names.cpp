#include "../src/calc_names.hpp"

#include <cassert>
#include <type_traits>

static_assert(std::is_same<decltype(Sass::Calc::getArgumentsLength(Sass::Calc::OTHER)), size_t>::value,
  "calc arity must be represented as size_t");

int main()
{
  using namespace Sass::Calc;
  TEST_BEGIN();
  TEST_CASE("calculation function arities", [] {
    assert(getArgumentsLength(OTHER) == 0);
    assert(getArgumentsLength(SQRT) == 1);
    assert(getArgumentsLength(ABS) == 1);
    assert(getArgumentsLength(POW) == 2);
    assert(getArgumentsLength(CLAMP) == 3);
  });
  TEST_CASE("calculation function parsing", [] {
    assert(Parse("ATAN2") == ATAN2);
    assert(Parse("CaLc-SiZe") == Sass::Calc::SIZE);
    assert(Parse(sass::string("atan\xFF", 5)) == OTHER);
    assert(Parse(sass::string("calc-siz\xE9", 9)) == OTHER);
  });
  TEST_CASE("calculation and rounding function names", [] {
    assert(ToString(SQRT) == "sqrt");
    assert(ToString(OTHER).empty());
    assert(ToString(Sass::Calc::SIZE).empty());
    assert(ToString(static_cast<CFN>(255)).empty());
    assert(Sass::Round::ToString(Sass::Round::NEAREST) == "nearest");
    assert(Sass::Round::ToString(Sass::Round::OTHER).empty());
    assert(Sass::Round::ToString(static_cast<Sass::Round::RNDSTRAT>(255)).empty());
  });
  return TEST_END();
}
