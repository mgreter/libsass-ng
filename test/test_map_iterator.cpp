#include "content_helpers.h"
#include <sass.h>

#include <cassert>
#include <cstring>

int main()
{
  TEST_BEGIN();
  TEST_CASE("map iterator survives map and entry lifetimes", [] {
    SassValue* map = sass_make_map();
    SassValue* key1 = test_string("first", false);
    SassValue* key2 = test_string("second", false);
    SassValue* val1 = sass_make_number(1, "");
    SassValue* val2 = sass_make_number(2, "");
    sass_map_set(map, key1, val1);
    sass_map_set(map, key2, val2);
    sass_delete_value(key1);
    sass_delete_value(key2);
    sass_delete_value(val1);
    sass_delete_value(val2);
    SassMapIterator* it = sass_map_make_iterator(map);
    sass_delete_value(map);
    assert(it && !sass_map_iterator_exhausted(it));
    assert(std::strcmp(sass_string_get_value(sass_map_iterator_get_key(it)), "first") == 0);
    assert(sass_number_get_value(sass_map_iterator_get_value(it)) == 1);
    sass_map_iterator_next(it);
    assert(!sass_map_iterator_exhausted(it));
    assert(std::strcmp(sass_string_get_value(sass_map_iterator_get_key(it)), "second") == 0);
    assert(sass_number_get_value(sass_map_iterator_get_value(it)) == 2);
    sass_map_iterator_next(it);
    assert(sass_map_iterator_exhausted(it));
    assert(!sass_map_iterator_get_key(it) && !sass_map_iterator_get_value(it));
    sass_map_iterator_next(it);
    assert(sass_map_iterator_exhausted(it));
    sass_map_delete_iterator(it);
  });
  return TEST_END();
}
