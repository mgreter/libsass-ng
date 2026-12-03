#include "test.h"
#include <string.h>
#include <sass.h>

static void check_value_lifecycle(void)
{
  struct SassValue* list = sass_make_list(SASS_SPACE, true);
  struct SassValue* number = sass_make_number(2, "px");
  struct SassValue* text = sass_make_string("blue", false);
  struct SassValue* copy;
  struct SassValue* removed;
  struct SassValue* replacement;

  assert(sass_value_is_list(list));
  assert(sass_value_get_tag(list) == SASS_LIST);
  assert(sass_list_get_separator(list) == SASS_SPACE);
  assert(sass_list_get_is_bracketed(list));
  sass_list_push(list, number);
  sass_list_push(list, text);
  sass_delete_value(number);
  sass_delete_value(text);
  assert(sass_list_get_size(list) == 2);
  assert(sass_list_at(list, 2) == NULL);
  assert(sass_list_get_value(list, 2) == NULL);
  assert(sass_number_get_value(sass_list_at(list, 0)) == 2);
  assert(strcmp(sass_string_get_value(sass_list_at(list, 1)), "blue") == 0);

  copy = sass_clone_value(list);
  assert(sass_value_is_list(copy));
  sass_number_set_value(sass_list_at(list, 0), 9);
  assert(sass_number_get_value(sass_list_at(list, 0)) == 9);
  assert(sass_number_get_value(sass_list_at(copy, 0)) == 2);
  replacement = sass_make_number(4, "px");
  sass_list_set_value(list, 0, replacement);
  sass_delete_value(replacement);
  assert(sass_number_get_value(sass_list_at(list, 0)) == 4);
  sass_list_set_separator(list, SASS_COMMA);
  sass_list_set_is_bracketed(list, false);
  assert(sass_list_get_separator(list) == SASS_COMMA);
  assert(!sass_list_get_is_bracketed(list));

  removed = sass_list_shift(list, NULL);
  assert(removed != NULL && sass_number_get_value(removed) == 4);
  sass_delete_value(removed);
  removed = sass_list_pop(list, NULL);
  assert(removed != NULL && strcmp(sass_string_get_value(removed), "blue") == 0);
  sass_delete_value(removed);
  assert(sass_list_get_size(list) == 0);
  assert(sass_list_pop(list, NULL) == NULL);
  assert(sass_list_shift(list, NULL) == NULL);
  sass_delete_value(copy);
  sass_delete_value(list);
}

static void check_map_iterator_ownership(void)
{
  struct SassValue* map = sass_make_map();
  struct SassValue* key = sass_make_string("key", true);
  struct SassValue* value = sass_make_number(12, "em");
  struct SassMapIterator* iterator;
  struct SassValue* borrowed;

  sass_map_set(map, key, value);
  sass_delete_value(key);
  sass_delete_value(value);
  key = sass_make_string("key", true);
  borrowed = sass_map_get(map, key);
  assert(borrowed != NULL && sass_number_get_value(borrowed) == 12);
  sass_delete_value(key);

  iterator = sass_map_make_iterator(map);
  assert(iterator != NULL && !sass_map_iterator_exhausted(iterator));
  sass_delete_value(map);
  borrowed = sass_map_iterator_get_key(iterator);
  assert(borrowed != NULL && strcmp(sass_string_get_value(borrowed), "key") == 0);
  borrowed = sass_map_iterator_get_value(iterator);
  assert(borrowed != NULL && sass_number_get_value(borrowed) == 12);
  sass_map_iterator_next(iterator);
  assert(sass_map_iterator_exhausted(iterator));
  assert(sass_map_iterator_get_key(iterator) == NULL);
  assert(sass_map_iterator_get_value(iterator) == NULL);
  sass_map_iterator_next(iterator);
  assert(sass_map_iterator_exhausted(iterator));
  sass_map_delete_iterator(iterator);

  value = sass_make_boolean(true);
  assert(sass_map_make_iterator(value) == NULL);
  sass_delete_value(value);
}

static void check_scalar_operations(void)
{
  struct SassValue* left = sass_make_number(2, "px");
  struct SassValue* right = sass_make_number(3, "px");
  struct SassValue* result = sass_value_op(ADD, left, right);
  struct SassValue* rendered;
  struct SassValue* failure;

  assert(sass_value_is_number(result));
  assert(sass_number_get_value(result) == 5);
  assert(strcmp(sass_number_get_unit(result), "px") == 0);
  rendered = sass_value_stringify(result, false, 10);
  assert(sass_value_is_string(rendered));
  assert(strstr(sass_string_get_value(rendered), "5px") != NULL);
  sass_delete_value(rendered);

  failure = sass_value_op(ASSIGN, left, right);
  assert(sass_value_is_error(failure));
  assert(strstr(sass_error_get_message(failure), "not implemented") != NULL);
  sass_delete_value(failure);

  sass_number_set_value(left, 4);
  sass_number_set_unit(left, "ms");
  assert(sass_number_get_value(left) == 4);
  assert(strcmp(sass_number_get_unit(left), "ms") == 0);
  sass_delete_value(left);
  sass_delete_value(right);

  result = sass_make_warning("warning text");
  assert(sass_value_is_warning(result));
  assert(strcmp(sass_warning_get_message(result), "warning text") == 0);
  sass_warning_set_message(result, "updated warning");
  assert(strcmp(sass_warning_get_message(result), "updated warning") == 0);
  sass_delete_value(result);

  result = sass_make_error("error text");
  assert(sass_value_is_error(result));
  sass_error_set_message(result, "updated error");
  assert(strcmp(sass_error_get_message(result), "updated error") == 0);
  sass_delete_value(result);

  result = sass_make_null();
  assert(sass_value_is_null(result));
  sass_delete_value(result);
  sass_delete_value(NULL);
}

int main(void)
{
  TEST_BEGIN();
  TEST_RUN(check_value_lifecycle());
  TEST_RUN(check_map_iterator_ownership());
  TEST_RUN(check_scalar_operations());
  return TEST_END();
}
