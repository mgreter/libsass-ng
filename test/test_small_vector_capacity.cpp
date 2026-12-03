#include "../src/sfl/small_vector.hpp"

#include <cassert>
#include <iterator>
#include <memory>
#include <stdexcept>

namespace {
std::size_t allocated = 0;
std::size_t deallocated = 0;
int active = 0;

template <class T>
struct TrackingAllocator {
  typedef T value_type;
  TrackingAllocator() = default;
  template <class U> TrackingAllocator(const TrackingAllocator<U>&) {}
  T* allocate(std::size_t n) {
    T* p = std::allocator<T>().allocate(n);
    allocated += n;
    return p;
  }
  void deallocate(T* p, std::size_t n) {
    deallocated += n;
    std::allocator<T>().deallocate(p, n);
  }
};

struct Value {
  explicit Value(int v = 0) : value(v) { ++active; }
  Value(const Value& rhs) : value(rhs.value) {
    if (value == 4) throw std::runtime_error("copy failed");
    ++active;
  }
  Value(Value&& rhs) noexcept : value(rhs.value) { ++active; }
  ~Value() { --active; }
  int value;
};

struct InputIterator {
  typedef std::input_iterator_tag iterator_category;
  typedef Value value_type;
  typedef std::ptrdiff_t difference_type;
  typedef const Value* pointer;
  typedef const Value& reference;
  pointer ptr;
  reference operator*() const { return *ptr; }
  InputIterator& operator++() { ++ptr; return *this; }
  bool operator==(const InputIterator& other) const { return ptr == other.ptr; }
  bool operator!=(const InputIterator& other) const { return !(*this == other); }
};
}

int main()
{
  TEST_BEGIN();
  TEST_CASE("small vector growth preserves elements and allocator accounting", [] {
    {
      sfl::small_vector<int, 2, TrackingAllocator<int>> v;
      assert(v.size() == 0 && v.capacity() == 2);
      v.push_back(1);
      v.push_back(2);
      v.push_back(3);
      assert(v.size() == 3 && v.capacity() >= 3);
      assert(v[0] == 1 && v[2] == 3);
      assert(allocated == v.capacity());
      const std::size_t old_capacity = v.capacity();
      while (v.size() <= old_capacity) v.push_back(static_cast<int>(v.size()));
      assert(deallocated == old_capacity);
      assert(allocated - deallocated == v.capacity());
      assert(v[0] == 1 && v[2] == 3);
    }
    assert(deallocated == allocated);
  });
  TEST_CASE("small vector insertion reallocates and preserves order", [] {
    allocated = deallocated = 0;
    {
      sfl::small_vector<int, 2, TrackingAllocator<int>> v;
      v.reserve(4);
      while (v.size() < v.capacity()) v.push_back(static_cast<int>(v.size()));
      const std::size_t old_capacity = v.capacity();
      auto inserted = v.emplace(v.cbegin() + 1, 42);
      assert(*inserted == 42 && v[0] == 0 && v[2] == 1);
      assert(deallocated == old_capacity);
      assert(allocated - deallocated == v.capacity());
    }
    assert(deallocated == allocated);
  });
  TEST_CASE("zero-inline-capacity reserve preserves values", [] {
    allocated = deallocated = 0;
    {
      sfl::small_vector<int, 0, TrackingAllocator<int>> v;
      v.reserve(4);
      v.push_back(7);
      const std::size_t old_capacity = v.capacity();
      v.reserve(10);
      assert(v.size() == 1 && v[0] == 7 && v.capacity() >= 10);
      assert(deallocated == old_capacity);
      assert(allocated - deallocated == v.capacity());
    }
    assert(deallocated == allocated);
  });
  TEST_CASE("small vector construction cleans up after input-copy failure", [] {
    allocated = deallocated = 0;
    {
      Value values[] = {Value(0), Value(1), Value(2), Value(3), Value(4)};
      bool caught = false;
      try {
        sfl::small_vector<Value, 2, TrackingAllocator<Value>> v(
          InputIterator{values}, InputIterator{values + 5});
      } catch (const std::runtime_error&) {
        caught = true;
      }
      assert(caught && active == 5);
      assert(allocated > 2 && deallocated == allocated);
    }
    assert(active == 0);
  });
  return TEST_END();
}
