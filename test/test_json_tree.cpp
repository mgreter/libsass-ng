#include "../src/json.hpp"

#include <cassert>
#include <cstdlib>
#include <cstring>
#include <limits>

static void check_encoded(const JsonNode* node, const char* expected)
{
  char* encoded = json_encode(node);
  assert(encoded != nullptr);
  assert(std::strcmp(encoded, expected) == 0);
  assert(json_validate(encoded));
  std::free(encoded);
}

static void check_decoding()
{
  const char* valid[] = {
    "null", "false", "true", "0", "-0", "123456789", "-12.5",
    "1e2", "1E+2", "1e-2", "0.125", "\"\"", "[]", "{}",
    " \t\r\n[null,false,true,-1.25e+2,\"text\",[],{}] \t\r\n",
    "{\"a\":[1,{\"b\":false}],\"c\":null}"
  };
  for (const char* input : valid) {
    assert(json_validate(input));
    JsonNodeOwner node(json_decode(input));
    assert(node);
    assert(json_check(node.get(), nullptr));
    char* encoded = json_encode(node.get());
    assert(json_validate(encoded));
    JsonNodeOwner copy(json_decode(encoded));
    assert(copy && json_check(copy.get(), nullptr));
    check_encoded(copy.get(), encoded);
    std::free(encoded);
  }

  const char* invalid[] = {
    "", " ", "n", "nul", "Null", "fals", "tru", "true false",
    "+1", ".5", "1.", "01", "-", "1e", "1e+", "1E-", "NaN",
    "[", "[true", "[1 2]", "[1,]", "[,1]", "{", "{1:2}",
    "{\"a\" 1}", "{\"a\":}", "{\"a\":1,}", "{\"a\":1 \"b\":2}",
    "\"unterminated", "\"\\q\"", "\"line\nbreak\"", "\"\\u00GG\"",
    "\"\\u123\"", "\"\\uD800\"", "\"\\uD800x\"", "\"\\uD800\\xDC00\"",
    "\"\\uD800\\u0041\"", "\"\\uDC00\\uDC00\"", "{}x"
  };
  for (const char* input : invalid) {
    assert(!json_validate(input));
    JsonNodeOwner node(json_decode(input));
    assert(!node);
  }

  JsonNodeOwner number(json_decode("-12.5e+2"));
  assert(number && number->tag == JSON_NUMBER && number->number_ == -1250);
  JsonNodeOwner boolean(json_decode("false"));
  assert(boolean && boolean->tag == JSON_BOOL && !boolean->bool_);
}

static void check_unicode_and_escaping()
{
  const char* input = "\"\\b\\f\\n\\r\\t\\/\\\"\\\\\\u0041\\u00e9\\u20AC\\uD83D\\uDE00\"";
  const char* decoded = "\b\f\n\r\t/\"\\A\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80";
  const char* encoded = "\"\\b\\f\\n\\r\\t/\\\"\\\\A\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80\"";
  assert(json_validate(input));
  JsonNodeOwner text(json_decode(input));
  assert(text && text->tag == JSON_STRING);
  assert(std::strcmp(text->string_, decoded) == 0);
  check_encoded(text.get(), encoded);
  char* string = json_encode_string(decoded);
  assert(std::strcmp(string, encoded) == 0);
  std::free(string);

  JsonNodeOwner controls(json_mkstring("\x01\x1F"));
  check_encoded(controls.get(), "\"\\u0001\\u001F\"");
  for (unsigned int code = 1; code < 32; ++code) {
    const char control[] = { static_cast<char>(code), '\0' };
    JsonNodeOwner original(json_mkstring(control));
    char* escaped = json_encode(original.get());
    assert(escaped && json_validate(escaped));
    JsonNodeOwner roundtrip(json_decode(escaped));
    assert(roundtrip && roundtrip->tag == JSON_STRING);
    assert(std::strcmp(roundtrip->string_, control) == 0);
    std::free(escaped);
  }
  JsonNodeOwner unicode(json_mkstring("\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80"));
  check_encoded(unicode.get(), "\"\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80\"");

  const char* invalid_utf8[] = {
    "\"\x80\"", "\"\xC0\xAF\"", "\"\xC2\"", "\"\xC2 \"",
    "\"\xE0\x80\x80\"", "\"\xED\xA0\x80\"", "\"\xE2 \xAC\"",
    "\"\xE2\x82 \"", "\"\xF0\x80\x80\x80\"", "\"\xF4\x90\x80\x80\"",
    "\"\xF1 \x80\x80\"", "\"\xF1\x80 \x80\"", "\"\xF1\x80\x80 \"",
    "\"\xF5\x80\x80\x80\""
  };
  for (const char* value : invalid_utf8) {
    assert(!json_validate(value));
    JsonNodeOwner node(json_decode(value));
    assert(!node);
  }
}

static void check_tree_mutation()
{
  JsonNodeOwner array(json_mkarray());
  JsonNode* middle = json_mknumber(2);
  JsonNode* first = json_mknumber(1);
  JsonNode* last = json_mknumber(3);
  json_prepend_element(array.get(), middle);
  json_prepend_element(array.get(), first);
  json_append_element(array.get(), last);
  assert(array->children.head == first && array->children.tail == last);
  assert(first->next == middle && middle->prev == first);
  assert(middle->next == last && last->prev == middle);
  assert(json_first_child(array.get()) == first);
  assert(json_find_element(array.get(), 1) == middle);
  assert(json_find_element(array.get(), -1) == nullptr);
  assert(json_find_element(array.get(), 3) == nullptr);
  assert(json_find_element(nullptr, 0) == nullptr);
  assert(json_find_element(first, 0) == nullptr);
  assert(json_first_child(nullptr) == nullptr);
  assert(json_first_child(first) == nullptr);
  assert(json_check(array.get(), nullptr));
  check_encoded(array.get(), "[1,2,3]");

  json_remove_from_parent(middle);
  assert(middle->parent == nullptr && middle->prev == nullptr && middle->next == nullptr);
  assert(first->next == last && last->prev == first);
  json_delete(middle);
  json_delete(first);
  assert(array->children.head == last && last->prev == nullptr);
  json_delete(last);
  assert(array->children.head == nullptr && array->children.tail == nullptr);
  check_encoded(array.get(), "[]");

  JsonNodeOwner object(json_mkobject());
  json_prepend_member(object.get(), "second", json_mkbool(false));
  json_prepend_member(object.get(), "first", json_mknull());
  json_append_member(object.get(), "third", json_mkstring("value"));
  assert(json_check(object.get(), nullptr));
  check_encoded(object.get(), "{\"first\":null,\"second\":false,\"third\":\"value\"}");
  assert(json_find_member(nullptr, "first") == nullptr);
  assert(json_find_member(array.get(), "first") == nullptr);
  assert(json_find_member(object.get(), "missing") == nullptr);
  JsonNode* member = json_find_member(object.get(), "second");
  assert(member && member->tag == JSON_BOOL && !member->bool_);
  json_remove_from_parent(member);
  assert(member->key == nullptr && member->parent == nullptr);
  json_append_element(array.get(), member);
  check_encoded(array.get(), "[false]");
  check_encoded(object.get(), "{\"first\":null,\"third\":\"value\"}");
  json_delete(json_find_member(object.get(), "third"));
  json_delete(json_find_member(object.get(), "first"));
  assert(json_check(object.get(), nullptr));
  check_encoded(object.get(), "{}");
}

static void check_pretty_printing_and_numbers()
{
  JsonNodeOwner node(json_decode("{\"values\":[null,true,false,1,\"x\",[],{}]}"));
  assert(node);
  char* result = json_stringify(node.get(), "  ");
  assert(std::strcmp(result,
    "{\n  \"values\": [\n    null,\n    true,\n    false,\n    1,\n    \"x\",\n    [],\n    {}\n  ]\n}") == 0);
  assert(json_validate(result));
  std::free(result);

  const double values[] = { 0, -1.25, 1e20, 1e-20 };
  for (double value : values) {
    JsonNodeOwner number(json_mknumber(value));
    char* encoded = json_encode(number.get());
    JsonNodeOwner decoded(json_decode(encoded));
    assert(decoded && decoded->tag == JSON_NUMBER && decoded->number_ == value);
    std::free(encoded);
  }
  const double non_finite[] = {
    (std::numeric_limits<double>::infinity)(),
    -(std::numeric_limits<double>::infinity)(),
    (std::numeric_limits<double>::quiet_NaN)()
  };
  for (double value : non_finite) {
    JsonNodeOwner number(json_mknumber(value));
    check_encoded(number.get(), "null");
  }
}

static void check_integrity_diagnostics()
{
  char message[256] = {};
  JsonNodeOwner array(json_mkarray());
  JsonNode* child = json_mknumber(1);
  json_append_element(array.get(), child);
  array->children.tail = nullptr;
  assert(!json_check(array.get(), message));
  assert(std::strcmp(message, "tail is NULL, but head is not") == 0);
  array->children.tail = child;
  child->parent = nullptr;
  assert(!json_check(array.get(), message));
  assert(std::strcmp(message, "child does not point back to parent") == 0);
  child->parent = array.get();
  assert(json_check(array.get(), message));
  array->children.head = nullptr;
  assert(!json_check(array.get(), message));
  assert(std::strcmp(message, "head is NULL, but tail is not") == 0);
  array->children.head = child;
  child->prev = child;
  assert(!json_check(array.get(), message));
  assert(std::strcmp(message, "First child's prev pointer is not NULL") == 0);
  child->prev = nullptr;
  child->next = child;
  assert(!json_check(array.get(), message));
  assert(std::strcmp(message, "child->next == child (cycle)") == 0);
  child->next = nullptr;
  JsonNode* second = json_mknumber(2);
  json_append_element(array.get(), second);
  second->next = child;
  assert(!json_check(array.get(), message));
  assert(std::strcmp(message, "child->next == head (cycle)") == 0);
  second->next = nullptr;
  second->prev = nullptr;
  assert(!json_check(array.get(), message));
  assert(std::strcmp(message, "child->next does not point back to child") == 0);
  second->prev = child;
  array->children.tail = child;
  assert(!json_check(array.get(), message));
  assert(std::strcmp(message,
    "tail does not match pointer found by starting at head and following next links") == 0);
  array->children.tail = second;
  char key[] = "key";
  child->key = key;
  assert(!json_check(array.get(), message));
  assert(std::strcmp(message, "Array element's key is not NULL") == 0);
  child->key = nullptr;
  char invalid[] = "\x80";
  child->key = invalid;
  assert(!json_check(child, message));
  assert(std::strcmp(message, "key contains invalid UTF-8") == 0);
  child->key = nullptr;
  assert(json_check(array.get(), message));

  JsonNodeOwner object(json_mkobject());
  JsonNode* member = json_mknull();
  json_append_member(object.get(), "member", member);
  char* member_key = member->key;
  member->key = nullptr;
  assert(!json_check(object.get(), message));
  assert(std::strcmp(message, "Object member's key is NULL") == 0);
  member->key = member_key;
  assert(json_check(object.get(), message));

  JsonNodeOwner text(json_mkstring("valid"));
  char* saved = text->string_;
  text->string_ = nullptr;
  assert(!json_check(text.get(), message));
  assert(std::strcmp(message, "string_ is NULL") == 0);
  assert(!json_check(text.get(), nullptr));
  text->string_ = invalid;
  assert(!json_check(text.get(), message));
  assert(std::strcmp(message, "string_ contains invalid UTF-8") == 0);
  assert(!json_check(text.get(), nullptr));
  json_append_member(object.get(), "invalid-child", text.release());
  assert(!json_check(object.get(), message));
  member = json_find_member(object.get(), "invalid-child");
  member->string_ = saved;
  assert(json_check(object.get(), message));
}

int main()
{
  TEST_BEGIN();
  TEST_RUN(check_decoding());
  TEST_RUN(check_unicode_and_escaping());
  TEST_RUN(check_tree_mutation());
  TEST_RUN(check_pretty_printing_and_numbers());
  TEST_RUN(check_integrity_diagnostics());
  return TEST_END();
}
