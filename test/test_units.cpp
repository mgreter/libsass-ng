#include "../src/units.hpp"
#include "../src/ast_values.hpp"

#include <cassert>
#include <type_traits>
#include <utility>

static_assert(std::is_copy_assignable<Sass::Units>::value, "Units should be copy assignable");
static_assert(std::is_move_assignable<Sass::Units>::value, "Units should be move assignable");
static_assert(!std::is_copy_assignable<Sass::Number>::value, "Number has reference-counted identity");
static_assert(!std::is_move_assignable<Sass::Number>::value, "Number has reference-counted identity");

int main()
{
  TEST_BEGIN();
  TEST_CASE("unit-string copy, move, and self assignment", [] {
    Sass::Units source("px*em/s"), destination("deg*rad/ms");
    assert(source.unit() == "px*em/s");
    assert(destination.unit() == "deg*rad/ms");
    destination = source;
    assert(destination.unit() == "px*em/s");
    source.unit("vh*vw/s");
    assert(destination.unit() == "px*em/s");
    destination = std::move(source);
    assert(destination.unit() == "vh*vw/s");
    assert(source.unit() == Sass::Units(source).unit());
    destination = destination;
    assert(destination.unit() == "vh*vw/s");
    destination = std::move(destination);
    assert(destination.unit() == "vh*vw/s");
    Sass::Units unitless;
    destination = unitless;
    assert(destination.unit().empty());
    Sass::Units moveSource("em*px/s");
    assert(moveSource.unit() == "em*px/s");
    Sass::Units moved(std::move(moveSource));
    assert(moved.unit() == "em*px/s");
    assert(moveSource.unit() == Sass::Units(moveSource).unit());
  });
  TEST_CASE("unit reduction and standard-unit conversion", [] {
    Sass::Units reducible("px*ms*cm/s*in*foo");
    double factor = reducible.reduce();
    assert(factor == Sass::conversion_factor("ms", "s") * Sass::conversion_factor("px", "in"));
    assert(reducible.unit() == "cm/foo");
    Sass::Units noMatches("px/s*deg");
    const sass::string unchanged = noMatches.unit();
    assert(noMatches.reduce() == 1 && noMatches.unit() == unchanged);
    assert(Sass::conversion_factor(static_cast<Sass::UnitType>(255), Sass::PX,
      Sass::LENGTH, Sass::LENGTH) == 0);
    assert(Sass::get_standard_unit(Sass::INCOMMENSURABLE) == Sass::UNKNOWN);
    assert(Sass::get_standard_unit(Sass::LENGTH) == Sass::PX);
    assert(sass::string(Sass::unit_to_string(Sass::UNKNOWN)).empty());
    assert(sass::string(Sass::unit_to_string(Sass::PX)) == "px");
  });
  TEST_CASE("unit compatibility matrix", [] {
    struct TestCase {
      const char* left;
      const char* right;
      bool compatible;
    };
    const TestCase cases[] = {
      {"em", "cqmax", true}, {"dvh", "px", true}, {"deg", "turn", true},
      {"dpi", "dppx", true}, {"Hz", "kHz", true}, {"s", "ms", true},
      {"PX", "vmin", true}, {"deg", "ms", false}, {"px", "dpi", false},
      {"Hz", "s", false}, {"foo", "px", true}, {"foo", "bar", true},
      {"%", "px", true},
    };
    for (const auto& test : cases) {
      const Sass::Units left(test.left), right(test.right);
      assert(left.hasPossiblyCompatibleUnits(right) == test.compatible);
      assert(right.hasPossiblyCompatibleUnits(left) == test.compatible);
      assert(left.hasPossiblyCompatibleUnits(right, true) == test.compatible);
    }
  });
  return TEST_END();
}
