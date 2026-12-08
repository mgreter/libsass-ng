#include "../src/extender.hpp"
#include "../src/ast_selectors.hpp"
#include "../src/permutate.hpp"

#include <cassert>
#include <cstdlib>
#include <new>

namespace {
bool countAllocations = false;
size_t allocations = 0;

void checkAllocatorCount()
{
#ifdef SASS_CUSTOM_ALLOCATOR
  assert(allocations == 0);
#endif
}
}

void* operator new(size_t size)
{
  if (countAllocations) ++allocations;
  if (void* ptr = std::malloc(size ? size : 1)) return ptr;
  throw std::bad_alloc();
}

void operator delete(void* ptr) noexcept
{
  std::free(ptr);
}

int main()
{
  TEST_BEGIN();
  using namespace Sass;
  const SourceSpan span;
  const BackTraces traces;
  const sass::vector<sass::vector<int>> groups{{1, 2}, {3, 4}, {5, 6}};
  sass::vector<ComplexSelectorObj> selectors;
  for (size_t i = 0; i < 32; ++i) {
    selectors.emplace_back(new ComplexSelector(span));
  }

  TEST_CASE("extension box indexes copy and move without allocation", [&] {
    countAllocations = true;
    ExtensionStore::BoxIndex index;
    for (size_t i = 0; i < selectors.size(); ++i) {
      index.byHash[i].push_back(selectors[i].ptr());
      index.occurrences[selectors[i].ptr()] = 1;
    }
    ExtensionStore::BoxIndex copy(index);
    decltype(ExtensionStore::boxIndexes) indexes;
    indexes.emplace(nullptr, std::move(copy));
    const auto& moved = indexes.at(nullptr);
    assert(moved.byHash.size() == selectors.size());
    for (size_t i = 0; i < selectors.size(); ++i) {
      assert(moved.byHash.at(i).front() == selectors[i].ptr());
      assert(moved.occurrences.at(selectors[i].ptr()) == 1);
    }
    countAllocations = false;
    checkAllocatorCount();
  });
  TEST_CASE("selector permutation variants preserve ordering", [&] {
    const auto paths = permutate(groups, traces, span);
    const auto alternate = permutateAlt(groups, traces, span);
    assert(paths.size() == 8 && alternate.size() == 8);
    assert(paths[1][0] == 2 && paths[1][2] == 5);
    assert(alternate[1][0] == 1 && alternate[1][2] == 6);
  });
  return TEST_END();
}
