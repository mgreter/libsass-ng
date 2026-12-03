#include "../src/ast_values.hpp"

#include <cassert>
#include <cstdio>
#include <limits>

using namespace Sass;

static void check_bounds(Value& value)
{
  const size_t maximum = (std::numeric_limits<size_t>::max)();
  Iterator cursor = value.start();
  const Iterator end = value.stop();
  ++cursor;
  ++cursor;
  assert(cursor != end && cursor.isLast());
  cursor += maximum;
  assert(cursor == end);
  cursor += maximum;
  assert(cursor == end);
  cursor -= maximum;
  assert(cursor == value.start());
  cursor += 2;
  assert(cursor.isLast());
  cursor += 1;
  assert(cursor == end);
  cursor += 0;
  assert(cursor == end);
}

int main()
{
  const SourceSpan span = SourceSpan::internal32("iterator-bounds");
  ValueObj one(new Number(span, 1));
  ValueObj two(new Number(span, 2));
  ValueObj three(new Number(span, 3));
  List list(span);
  list.append(one);
  list.append(two);
  list.append(three);
  Map map(span);
  map.insertOrSet(one, three);
  map.insertOrSet(two, one);
  map.insertOrSet(three, two);
  TEST_BEGIN();
  TEST_CASE("list iterator bounds saturate", [&] { check_bounds(list); });
  TEST_CASE("map iterator bounds saturate", [&] { check_bounds(map); });
  TEST_CASE("empty and singleton iterators saturate", [&] {
    Iterator empty = Iterator(nullptr, false);
    empty += (std::numeric_limits<size_t>::max)();
    assert(empty == Iterator(nullptr, true));
    Iterator single = one->start();
    single += 0;
    assert(single == one->start());
    single += (std::numeric_limits<size_t>::max)();
    assert(single == one->stop());
    single += 0;
    assert(single == one->stop());
  });
  std::puts("Iterator bounds and saturating advancement passed");
  return TEST_END();
}
