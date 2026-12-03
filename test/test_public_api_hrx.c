#include "test.h"
#include <sass.h>

static struct SassHrx* parse(const char* text, size_t length)
{
  struct SassHrx* archive = NULL;
  size_t offset = 999;
  assert(sass_hrx_parse_copy(text, length, &archive, &offset) == SASS_HRX_OK);
  assert(archive != NULL && offset == 0);
  return archive;
}

static void reject(const char* text, size_t length, enum SassHrxStatus expected)
{
  struct SassHrx* archive = (struct SassHrx*)1;
  size_t offset = 999;
  assert(sass_hrx_parse_copy(text, length, &archive, &offset) == expected);
  assert(archive == NULL && offset <= length);
}

static void empty_and_arguments(void)
{
  struct SassHrx* archive = parse(NULL, 0);
  size_t length = 99;
  assert(sass_hrx_get_count(archive) == 0);
  assert(sass_hrx_get_path(archive, 0) == NULL);
  assert(sass_hrx_get_content(archive, 0, &length) == NULL && length == 0);
  sass_hrx_delete(archive);
  assert(sass_hrx_parse_copy(NULL, 1, &archive, NULL) == SASS_HRX_INVALID_ARGUMENT);
  assert(archive == NULL);
  sass_hrx_delete(NULL);
  assert(sass_hrx_parse_copy("", 0, NULL, NULL) == SASS_HRX_INVALID_ARGUMENT);
  assert(strcmp(sass_hrx_get_status_message(SASS_HRX_INVALID_ARCHIVE), "invalid HRX archive") == 0);
}

static void entries_and_newlines(void)
{
  const char input[] = "<====>\ncomment\n<====> dir/\n\n<====> dir/first\nfirst\n\n<====> empty\n<====> last\nlast\n";
  struct SassHrx* archive = parse(input, sizeof(input) - 1);
  size_t n;
  const char* content;
  assert(sass_hrx_get_count(archive) == 4);
  assert(strcmp(sass_hrx_get_path(archive, 0), "dir") == 0);
  assert(sass_hrx_get_is_directory(archive, 0));
  assert(sass_hrx_get_content(archive, 0, &n) == NULL && n == 0);
  assert(strcmp(sass_hrx_get_path(archive, 1), "dir/first") == 0);
  content = sass_hrx_get_content(archive, 1, &n);
  assert(n == 6 && memcmp(content, "first\n", n) == 0);
  content = sass_hrx_get_content(archive, 2, &n);
  assert(n == 0 && content != NULL);
  content = sass_hrx_get_content(archive, 3, &n);
  assert(n == 5 && memcmp(content, "last\n", n) == 0);
  sass_hrx_delete(archive);
}

static void boundary_and_utf8(void)
{
  const char input[] = "<====> x\n<===> shorter\nbody\n";
  const char nul[] = "<=> x\na\0b";
  struct SassHrx* archive = parse(input, sizeof(input) - 1);
  size_t n;
  const char* content = sass_hrx_get_content(archive, 0, &n);
  assert(n == strlen("<===> shorter\nbody\n"));
  assert(memcmp(content, "<===> shorter\nbody\n", n) == 0);
  sass_hrx_delete(archive);
  archive = parse(nul, sizeof(nul) - 1);
  content = sass_hrx_get_content(archive, 0, &n);
  assert(n == 3 && memcmp(content, "a\0b", n) == 0);
  sass_hrx_delete(archive);
  reject("<=> x\n\xc0\x80", 9, SASS_HRX_INVALID_UTF8);
  reject("<=> x\n\xed\xa0\x80", 9, SASS_HRX_INVALID_UTF8);
  reject("<=> x\n\xf4\x90\x80\x80", 10, SASS_HRX_INVALID_UTF8);
}

static void invalid_archives(void)
{
  const char* invalid[] = {
    "prefix<=> x\na", "<=>", "<=> x", "<=>  \na", "<=> x\na\n<=>not-a-header\n",
    "<=> ../bad\na", "<=> /bad\na", "<=> a/../b\na", "<=> a\\b\na", "<=> c:bad\na",
    "<=> a\nx\n<=> a/b\ny", "<=> a/b\nx\n<=> a\ny",
    "<=> a/\nnot empty", "<=> a/\n<=> a/b\nx\n<=> a\ny"
  };
  size_t i;
  for (i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i)
    reject(invalid[i], strlen(invalid[i]), SASS_HRX_INVALID_ARCHIVE);
}

static void duplicate_warnings(void)
{
  const char input[] = "<=> a\nx\n<=> a\ny\n<=> a/\n<=> b\nz\n<=> b\nq";
  struct SassHrx* archive = parse(input, sizeof(input) - 1);
  size_t length;
  const char* value;
  assert(sass_hrx_get_count(archive) == 2);
  assert(sass_hrx_get_is_directory(archive, 0));
  value = sass_hrx_get_content(archive, 1, &length);
  assert(length == 1 && value[0] == 'q');
  assert(sass_hrx_get_warning_count(archive) == 3);
  assert(strcmp(sass_hrx_get_warning_path(archive, 0), "a") == 0);
  assert(strcmp(sass_hrx_get_warning_path(archive, 1), "a") == 0);
  assert(strcmp(sass_hrx_get_warning_path(archive, 2), "b") == 0);
  assert(sass_hrx_get_warning_offset(archive, 0) == (size_t)(strstr(input + 5, "<=> a") + 4 - input));
  assert(sass_hrx_get_warning_path(archive, 3) == NULL);
  assert(sass_hrx_get_warning_offset(archive, 3) == 0);
  sass_hrx_delete(archive);
}

static void serialization_roundtrip(void)
{
  struct SassHrx* archive = parse(NULL, 0);
  struct SassHrx* other = NULL;
  const char content[] = "<===> collision\n<====> too\n\0last\n";
  char* output = NULL;
  size_t length = 0, actual;
  const char* text;
  assert(sass_hrx_add_copy(archive, "dir", true, NULL, 0) == SASS_HRX_OK);
  assert(sass_hrx_add_copy(archive, "dir/a", false, content, sizeof(content) - 1) == SASS_HRX_OK);
  assert(sass_hrx_add_copy(archive, "empty", false, NULL, 0) == SASS_HRX_OK);
  assert(sass_hrx_add_copy(archive, "last", false, "x\n", 2) == SASS_HRX_OK);
  assert(sass_hrx_add_copy(archive, "dir/a/child", false, NULL, 0) == SASS_HRX_INVALID_ARCHIVE);
  assert(sass_hrx_add_copy(archive, "dir", false, NULL, 0) == SASS_HRX_INVALID_ARCHIVE);
  assert(sass_hrx_add_copy(archive, "../bad", false, NULL, 0) == SASS_HRX_INVALID_ARCHIVE);
  assert(sass_hrx_add_copy(archive, "bad", false, "\xff", 1) == SASS_HRX_INVALID_UTF8);
  assert(sass_hrx_add_copy(archive, "bad", true, "x", 1) == SASS_HRX_INVALID_ARGUMENT);
  assert(sass_hrx_get_count(archive) == 4);
  assert(sass_hrx_serialize(archive, &output, &length) == SASS_HRX_OK);
  assert(output != NULL && output[length] == 0);
  assert(sass_hrx_parse_copy(output, length, &other, NULL) == SASS_HRX_OK);
  assert(sass_hrx_get_count(other) == 4 && sass_hrx_get_is_directory(other, 0));
  text = sass_hrx_get_content(other, 1, &actual);
  assert(actual == sizeof(content) - 1 && memcmp(text, content, actual) == 0);
  text = sass_hrx_get_content(other, 2, &actual);
  assert(text != NULL && actual == 0);
  text = sass_hrx_get_content(other, 3, &actual);
  assert(actual == 2 && memcmp(text, "x\n", 2) == 0);
  sass_free_memory(output);
  sass_hrx_delete(other);
  sass_hrx_delete(archive);
}

struct release_record { int calls; char* bytes; size_t length; };
static void ADDCALL record_release(void* cookie, char* bytes, size_t length)
{
  struct release_record* record = (struct release_record*)cookie;
  ++record->calls;
  record->bytes = bytes;
  record->length = length;
}

static void explicit_content_ownership(void)
{
  char input[] = { '<', '=', '>', ' ', 'x', '\n', 'a', 0, 'b' };
  char value[] = { 'c', 0, 'd' };
  char invalid[] = { '!' };
  struct SassHrx* archive = NULL;
  struct release_record record = { 0, NULL, 0 };
  struct SassBuffer owned = { input, sizeof(input), record_release, &record };
  size_t n;
  const char* content;
  char* heap;

  assert(sass_hrx_parse_copy(input, sizeof(input), &archive, NULL) == SASS_HRX_OK);
  input[6] = 'z';
  content = sass_hrx_get_content(archive, 0, &n);
  assert(n == 3 && memcmp(content, "a\0b", n) == 0);
  sass_hrx_delete(archive);
  assert(sass_hrx_parse_borrow(input, sizeof(input), &archive, NULL) == SASS_HRX_OK);
  input[6] = 'q';
  content = sass_hrx_get_content(archive, 0, &n);
  assert(n == 3 && memcmp(content, "z\0b", n) == 0);
  sass_hrx_delete(archive);
  owned.bytes = invalid; owned.length = sizeof(invalid);
  assert(sass_hrx_parse_take(owned, &archive, NULL) == SASS_HRX_INVALID_ARCHIVE);
  assert(record.calls == 0 && invalid[0] == '!');
  owned.bytes = input; owned.length = sizeof(input);
  assert(sass_hrx_parse_take(owned, &archive, NULL) == SASS_HRX_OK);
  assert(record.calls == 1 && record.bytes == input && record.length == sizeof(input));
  assert(sass_hrx_add_copy(archive, "copy", false, value, sizeof(value)) == SASS_HRX_OK);
  value[0] = 'e';
  content = sass_hrx_get_content(archive, 1, &n);
  assert(n == 3 && memcmp(content, "c\0d", n) == 0);
  assert(sass_hrx_add_borrow(archive, "borrow", false, value, sizeof(value)) == SASS_HRX_OK);
  value[0] = 'f';
  content = sass_hrx_get_content(archive, 2, &n);
  assert(n == 3 && memcmp(content, "e\0d", n) == 0);
  owned.bytes = value; owned.length = sizeof(value);
  assert(sass_hrx_add_take(archive, "copy", false, owned) == SASS_HRX_INVALID_ARCHIVE);
  assert(record.calls == 1 && value[0] == 'f');
  assert(sass_hrx_add_take(archive, "take", false, owned) == SASS_HRX_OK);
  assert(record.calls == 2 && record.bytes == value && record.length == sizeof(value));
  heap = (char*)sass_alloc_memory(1);
  assert(heap != NULL);
  *heap = 'h';
  owned.bytes = heap; owned.length = 1; owned.release = NULL; owned.release_cookie = NULL;
  assert(sass_hrx_add_take(archive, "default", false, owned) == SASS_HRX_OK);
  content = sass_hrx_get_content(archive, 4, &n);
  assert(n == 1 && content[0] == 'h');
  sass_hrx_delete(archive);
  assert(record.calls == 2);
}

int main(void)
{
  TEST_BEGIN();
  TEST_RUN(empty_and_arguments());
  TEST_RUN(entries_and_newlines());
  TEST_RUN(boundary_and_utf8());
  TEST_RUN(invalid_archives());
  TEST_RUN(duplicate_warnings());
  TEST_RUN(serialization_roundtrip());
  TEST_RUN(explicit_content_ownership());
  return TEST_END();
}
