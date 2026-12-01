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
}
