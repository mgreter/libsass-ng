#include "../src/units.hpp"

#include <cassert>

int main()
{
  struct TestCase {
    const char* left;
    const char* right;
    bool compatible;
  };
  const TestCase cases[] = {
    {"em", "cqmax", true},
    {"dvh", "px", true},
    {"deg", "turn", true},
    {"dpi", "dppx", true},
    {"Hz", "kHz", true},
    {"s", "ms", true},
    {"PX", "vmin", true},
    {"deg", "ms", false},
    {"px", "dpi", false},
    {"Hz", "s", false},
    {"foo", "px", true},
    {"foo", "bar", true},
    {"%", "px", true},
  };
  for (const auto& test : cases) {
    const Sass::Units left(test.left), right(test.right);
    assert(left.hasPossiblyCompatibleUnits(right) == test.compatible);
    assert(right.hasPossiblyCompatibleUnits(left) == test.compatible);
    assert(left.hasPossiblyCompatibleUnits(right, true) == test.compatible);
  }
}
