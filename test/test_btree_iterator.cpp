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
  if (!(copy == converted && converted == const_copy && assigned == converted)) {
    std::cerr << "iterator copy or conversion changed position\n";
    std::abort();
  }
  ConstIterator old = const_copy++;
  if (!(old == converted && const_copy == tree.end())) {
    std::cerr << "const iterator post-increment failed\n";
    std::abort();
  }
}

}

int main()
{
  btree::btree_set<int> set;
  set.insert(7);
  check_iterators(set);
  btree::btree_map<int, int> map;
  map[7] = 42;
  check_iterators(map);
  set.clear();
  map.clear();

  for (int i = 0; i < 1000; ++i) {
    set.insert(i);
    map[i] = i * 2;
    if (set.size() != static_cast<std::size_t>(i + 1) ||
        map.size() != static_cast<std::size_t>(i + 1)) return 1;
  }
  for (int i = 0; i < 1000; ++i) {
    if (set.erase(i) != 1 || map.erase(i) != 1) return 1;
    if (set.size() != static_cast<std::size_t>(999 - i) ||
        map.size() != static_cast<std::size_t>(999 - i)) return 1;
  }
}
