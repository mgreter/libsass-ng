#include "../src/abseil/btree_map.h"
#include "../src/abseil/btree_set.h"

#include <cstdlib>
#include <iostream>
#include <type_traits>

namespace {

template <typename Tree>
void check_iterators(Tree& tree)
{
  typedef typename Tree::iterator Iterator;
  typedef typename Tree::const_iterator ConstIterator;
  static_assert(std::is_copy_constructible<Iterator>::value, "iterator must be copy constructible");
  static_assert(std::is_copy_constructible<ConstIterator>::value, "const iterator must be copy constructible");
  static_assert(std::is_convertible<Iterator, ConstIterator>::value, "mutable iterator must convert to const");
  static_assert(!std::is_convertible<ConstIterator, Iterator>::value, "const iterator must not convert to mutable");

  Iterator first = tree.begin();
  Iterator copy(first);
  ConstIterator converted = first;
  ConstIterator const_copy(converted);
  ConstIterator assigned = tree.end();
  assigned = copy;
  TEST_REQUIRE(copy == converted && converted == const_copy && assigned == converted,
    "iterator copy or conversion changed position");
  ConstIterator old = const_copy++;
  TEST_REQUIRE(old == converted && const_copy == tree.end(),
    "const iterator post-increment failed");
}

}

int main()
{
  btree::btree_set<int> set;
  btree::btree_map<int, int> map;
  TEST_BEGIN();
  TEST_CASE("B-tree set iterator conversion and increment", [&] {
    set.insert(7);
    check_iterators(set);
  });
  TEST_CASE("B-tree map iterator conversion and increment", [&] {
    map[7] = 42;
    check_iterators(map);
  });
  TEST_CASE("B-tree set and map growth and erasure", [&] {
    set.clear();
    map.clear();
    for (int i = 0; i < 1000; ++i) {
      set.insert(i);
      map[i] = i * 2;
      assert(set.size() == static_cast<std::size_t>(i + 1));
      assert(map.size() == static_cast<std::size_t>(i + 1));
    }
    for (int i = 0; i < 1000; ++i) {
      assert(set.erase(i) == 1);
      assert(map.erase(i) == 1);
      assert(set.size() == static_cast<std::size_t>(999 - i));
      assert(map.size() == static_cast<std::size_t>(999 - i));
    }
  });
  return TEST_END();
}
