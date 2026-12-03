#include "../src/tessil/ordered_map.h"

#include <cassert>
#include <cstddef>

struct CollidingHash {
  std::size_t operator()(int) const { return 7; }
};

int main()
{
  TEST_BEGIN();
  TEST_CASE("ordered lookup across colliding hashes", [] {
    tsl::ordered_map<int, int, CollidingHash> map;
    const auto& view = map;
    assert(view.find(1) == view.end());
    for (int i = 0; i < 100; ++i) map.insert({i, i * 2});
    for (int i = 0; i < 100; ++i) {
      auto found = view.find(i);
      assert(found != view.end() && found->first == i && found->second == i * 2);
    }
    assert(view.find(100) == view.end());
  });
  TEST_CASE("ordered lookup after erase", [] {
    tsl::ordered_map<int, int, CollidingHash> map;
    for (int i = 0; i < 100; ++i) map.insert({i, i * 2});
    const auto& view = map;
    map.erase(50);
    assert(view.find(50) == view.end());
    assert(view.find(51)->second == 102);
  });
  return TEST_END();
}
