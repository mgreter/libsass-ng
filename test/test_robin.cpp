#include "../src/tessil/robin_set.h"

#include <cassert>
#include <sstream>

struct Serializer {
  std::stringstream stream;

  template <typename T>
  void operator()(const T& value) {
    stream.write(reinterpret_cast<const char*>(&value), sizeof(value));
  }
};

struct Deserializer {
  std::stringstream& stream;

  template <typename T>
  T operator()() {
    T value;
    stream.read(reinterpret_cast<char*>(&value), sizeof(value));
    assert(stream);
    return value;
  }
};

int main()
{
  TEST_BEGIN();
  TEST_CASE("robin-set serialization and reserved capacity", [] {
    tsl::robin_set<int> original;
    original.reserve(100);
    original.insert(1);
    Serializer serializer;
    original.serialize(serializer);
    Deserializer deserializer{serializer.stream};
    auto restored = tsl::robin_set<int>::deserialize(deserializer, true);
    const auto buckets = restored.bucket_count();
    restored.insert(2);
    assert(restored.bucket_count() == buckets);
    assert(restored.count(1) == 1 && restored.count(2) == 1);
  });
  return TEST_END();
}
