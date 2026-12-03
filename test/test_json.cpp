#include "../src/json.hpp"
#include "../src/unicode.hpp"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#ifdef TEST_JSON_LIBRARY
extern "C" {
  void* __real_malloc(size_t);
  void* __real_calloc(size_t, size_t);
  void* __real_realloc(void*, size_t);
  void __real_free(void*);
}
#define JSON_TEST_MALLOC __real_malloc
#define JSON_TEST_CALLOC __real_calloc
#define JSON_TEST_REALLOC __real_realloc
#define JSON_TEST_FREE __real_free
#else
#define JSON_TEST_MALLOC std::malloc
#define JSON_TEST_CALLOC std::calloc
#define JSON_TEST_REALLOC std::realloc
#define JSON_TEST_FREE std::free
#endif

namespace {
#ifdef TEST_JSON_LIBRARY
  bool track_library_allocations = false;
#endif
  void* allocations[256] = {};
  int allocation_count = 0;
  int fail_at = -1;

  bool fail_allocation()
  {
    return allocation_count++ == fail_at;
  }

  void track(void* p)
  {
    if (!p) return;
    for (void*& allocation : allocations) {
      if (!allocation) {
        allocation = p;
        return;
      }
    }
    std::abort();
  }

  void untrack(void* p)
  {
    if (!p) return;
    for (void*& allocation : allocations) {
      if (allocation == p) {
        allocation = nullptr;
        return;
      }
    }
    std::abort();
  }

  void* test_malloc(size_t size)
  {
    if (fail_allocation()) return nullptr;
    void* p = JSON_TEST_MALLOC(size);
    track(p);
    return p;
  }

  void* test_calloc(size_t count, size_t size)
  {
    if (fail_allocation()) return nullptr;
    void* p = JSON_TEST_CALLOC(count, size);
    track(p);
    return p;
  }

  void* test_realloc(void* p, size_t size)
  {
    if (fail_allocation()) return nullptr;
    untrack(p);
    void* result = JSON_TEST_REALLOC(p, size);
    track(result ? result : p);
    return result;
  }

  void test_free(void* p)
  {
    untrack(p);
    JSON_TEST_FREE(p);
  }
}

#ifdef TEST_JSON_LIBRARY
extern "C" void* __wrap_malloc(size_t size)
{
  return track_library_allocations ? test_malloc(size) : __real_malloc(size);
}
extern "C" void* __wrap_calloc(size_t count, size_t size)
{
  return track_library_allocations ? test_calloc(count, size) : __real_calloc(count, size);
}
extern "C" void* __wrap_realloc(void* pointer, size_t size)
{
  return track_library_allocations ? test_realloc(pointer, size) : __real_realloc(pointer, size);
}
extern "C" void __wrap_free(void* pointer)
{
  if (track_library_allocations) test_free(pointer);
  else __real_free(pointer);
}
#else
#define malloc test_malloc
#define calloc test_calloc
#define realloc test_realloc
#define free test_free
#include "../src/json.cpp"
#undef malloc
#undef calloc
#undef realloc
#undef free
#endif

static void check_failures(void (*operation)())
{
  bool completed = false;
  int failures = 0;
  for (int failure = 0; failure < 256; ++failure) {
    allocation_count = 0;
    fail_at = failure;
    try {
      operation();
      completed = true;
    } catch (const std::bad_alloc&) {
      ++failures;
    }
    for (void* allocation : allocations) assert(!allocation);
    if (completed) break;
  }
  assert(completed && failures > 0);
  fail_at = -1;
}

static void decode()
{
  const char* input = "{\"a-long-key-with-enough-characters\":[\"a long string that grows the buffer\",{\"nested\":true}],\"other\":42}";
  JsonNodeOwner node(json_decode(input));
  assert(node);
  char* result = json_stringify(node.get(), nullptr);
  assert(std::strcmp(result, input) == 0);
  test_free(result);
}

static void encode_string()
{
  char* result = json_encode_string("a long string that grows the buffer");
  assert(std::strcmp(result, "\"a long string that grows the buffer\"") == 0);
  test_free(result);
}

static void construct_tree()
{
  JsonNodeOwner root(json_mkobject());
  JsonNode* children = json_append_owned_member(root.get(), "children", JsonNodeOwner(json_mkarray()));
  json_append_element(children, json_mkstring("value"));
  json_append_owned_member(root.get(), "number", JsonNodeOwner(json_mknumber(42)));
  char* result = json_stringify(root.get(), nullptr);
  assert(std::strcmp(result, "{\"children\":[\"value\"],\"number\":42}") == 0);
  test_free(result);
}

int main()
{
  TEST_BEGIN();
#ifdef TEST_JSON_LIBRARY
  track_library_allocations = true;
#endif
  TEST_CASE("JSON allocation failures recover for decoding", [] {
    check_failures(decode);
  });
  TEST_CASE("JSON allocation failures recover for string encoding", [] {
    check_failures(encode_string);
  });
  TEST_CASE("JSON allocation failures recover for tree construction", [] {
    check_failures(construct_tree);
  });
#ifndef TEST_JSON_LIBRARY
  TEST_CASE("string buffer allocation failure preserves content", [] {
    SB buffer;
    sb_init(&buffer);
    sb_puts(&buffer, "prefix");
    const int before = allocation_count;
    bool threw = false;
    try { sb_need(&buffer, (std::numeric_limits<size_t>::max)()); }
    catch (const std::bad_alloc&) { threw = true; }
    assert(threw && allocation_count == before);
    assert(std::strcmp(sb_finish(&buffer), "prefix") == 0);
    sb_puts(&buffer, "-after-growing-the-buffer");
    assert(std::strcmp(sb_finish(&buffer), "prefix-after-growing-the-buffer") == 0);
    sb_free(&buffer);
  });
#endif
  TEST_CASE("JSON rejects malformed syntax", [] {
    assert(!json_decode("{\"key\":[true,]}"));
  });
  TEST_CASE("JSON Unicode escaping and allocation cleanup", [] {
    {
      JsonNodeOwner node(json_decode("\"\\u00e9\\uD83D\\uDE00\\/\\\"\\\\\""));
      assert(node);
      char* result = json_stringify(node.get(), nullptr);
      assert(std::strcmp(result, "\"\xC3\xA9\xF0\x9F\x98\x80/\\\"\\\\\"") == 0);
      test_free(result);
    }
    assert(!json_decode("\"\\uD83D\\u0041\""));
    for (void* allocation : allocations) assert(!allocation);
  });
#ifdef TEST_JSON_LIBRARY
  track_library_allocations = false;
#endif
  return TEST_END();
}
