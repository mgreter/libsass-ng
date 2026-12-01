#include "../src/calc_names.hpp"

#include <cassert>
#include <type_traits>

static_assert(std::is_same<decltype(Sass::Calc::getArgumentsLength(Sass::Calc::OTHER)), size_t>::value,
  "calc arity must be represented as size_t");

int main()
{
  using namespace Sass::Calc;
  assert(getArgumentsLength(OTHER) == 0);
  assert(getArgumentsLength(SQRT) == 1);
  assert(getArgumentsLength(ABS) == 1);
  assert(getArgumentsLength(POW) == 2);
  assert(getArgumentsLength(CLAMP) == 3);
}
