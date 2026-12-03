#include "content_helpers.h"
#include "test.h"
#include <sass.h>

struct releases { int calls; char* bytes; size_t length; };
static void ADDCALL record_release(void* cookie, char* bytes, size_t length)
{
  struct releases* record = (struct releases*)cookie;
  ++record->calls; record->bytes = bytes; record->length = length;
}
static struct SassBuffer buffer(char* bytes, size_t length, struct releases* record)
{
  struct SassBuffer result = { bytes, length, record_release, record };
  return result;
}
static void content_imports(void)
{
  char source[] = { 'a','{','v',':','1','}' };
  char map[] = { 'm','a','p' };
  char bad[] = { 'a',0,'b' };
  struct releases source_release = { 0, NULL, 0 }, map_release = { 0, NULL, 0 };
  struct SassImport* import = NULL;
  struct SassCompiler* compiler;
  struct SassBuffer src = buffer(source, sizeof(source), &source_release);
  struct SassBuffer mapping = buffer(map, sizeof(map), &map_release);
  assert(sass_make_content_import_copy(source, sizeof(source), "/copy.scss", &import) == SASS_CONTENT_OK);
  source[4] = '2';
  compiler = sass_make_compiler(); assert(compiler && import);
  sass_compiler_set_suppress_stderr(compiler, true); sass_compiler_set_entry_point(compiler, import);
  sass_delete_import(import); sass_compiler_parse(compiler); sass_compiler_compile(compiler); sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0 && strstr(sass_compiler_get_output_string(compiler), "v: 1"));
  sass_delete_compiler(compiler);
  assert(sass_make_content_import_borrow(source, sizeof(source), "/borrow.scss", &import) == SASS_CONTENT_OK);
  source[4] = '3';
  compiler = sass_make_compiler(); assert(compiler && import);
  sass_compiler_set_suppress_stderr(compiler, true); sass_compiler_set_entry_point(compiler, import);
  sass_delete_import(import); sass_compiler_parse(compiler); sass_compiler_compile(compiler); sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0 && strstr(sass_compiler_get_output_string(compiler), "v: 2"));
  sass_delete_compiler(compiler);
  assert(sass_make_content_import_take(buffer(bad, sizeof(bad), &source_release), NULL, &import) == SASS_CONTENT_EMBEDDED_NUL);
  assert(import == NULL && source_release.calls == 0);
  assert(sass_make_content_import_take(src, NULL, &import) == SASS_CONTENT_OK && source_release.calls == 1);
  assert(source_release.bytes == source && source_release.length == sizeof(source)); sass_delete_import(import);
  assert(sass_make_import_copy("x", "x", source, sizeof(source), map, sizeof(map), SASS_IMPORT_SCSS, &import) == SASS_CONTENT_OK);
  sass_delete_import(import);
  assert(sass_make_import_borrow("x", "x", source, sizeof(source), map, sizeof(map), SASS_IMPORT_SCSS, &import) == SASS_CONTENT_OK);
  sass_delete_import(import);
  assert(sass_make_import_take("x", "x", src, src, SASS_IMPORT_SCSS, &import) == SASS_CONTENT_INVALID_ARGUMENT);
  assert(source_release.calls == 1 && import == NULL);
  assert(sass_make_import_take("x", "x", src, mapping, SASS_IMPORT_SCSS, &import) == SASS_CONTENT_OK);
  assert(source_release.calls == 2 && map_release.calls == 1 && map_release.bytes == map && map_release.length == sizeof(map));
  sass_delete_import(import);
  assert(sass_make_import_copy("x", "x", source, sizeof(source), bad, sizeof(bad), SASS_IMPORT_SCSS, &import) == SASS_CONTENT_EMBEDDED_NUL && !import);
  assert(sass_make_content_import_copy(NULL, 1, NULL, &import) == SASS_CONTENT_INVALID_ARGUMENT && !import);
}
static struct SassValue* trace_failure(struct SassValue* args, struct SassCompiler* compiler, void* cookie)
{
  (void)args; (void)compiler; (void)cookie; return test_error("failure");
}
static void source_map_length_and_lifetime(void)
{
  const char source[] = "@function wrap($x) { @return fail($x); } a { v: wrap(1); }";
  char map[] = { 'm','a','p','x' };
  struct SassImport* input = NULL; struct SassCompiler* compiler = sass_make_compiler();
  struct SassFunction* function = sass_make_function("fail($x)", trace_failure, NULL);
  const struct SassError* error; size_t i; int found = 0;
  assert(compiler && function);
  assert(sass_make_import_borrow("x.scss", "x.scss", source, sizeof(source)-1, map, 3,
    SASS_IMPORT_SCSS, &input) == SASS_CONTENT_OK);
  map[0] = 'z';
  sass_compiler_set_suppress_stderr(compiler,true); sass_compiler_set_entry_point(compiler,input);
  sass_delete_import(input); sass_compiler_add_custom_function(compiler,function);
  sass_compiler_parse(compiler); sass_compiler_compile(compiler); sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) != 0); error = sass_compiler_get_error(compiler);
  for (i = 0; i < sass_error_count_traces(error); ++i) {
    const struct SassTrace* trace = sass_error_get_trace(error,i);
    const struct SassSrcSpan* span = sass_trace_get_srcspan((struct SassTrace*)trace);
    struct SassSource* current = sass_srcspan_get_source((struct SassSrcSpan*)span);
    const char* actual = sass_source_get_srcmap(current);
    if (actual && strcmp(actual,"map") == 0) found = 1;
  }
  assert(found); sass_delete_compiler(compiler);
}
static void import_error_content(void)
{
  struct SassImport* import = sass_make_file_import("x");
  struct releases releases = { 0, NULL, 0 };
  char message[] = { 'e','r','r' }; char bad[] = { 'a',0,'b' };
  assert(import);
  assert(sass_import_set_error_message_copy(import, message, sizeof(message)) == SASS_CONTENT_OK);
  message[0] = 'x'; assert(strcmp(sass_import_get_error_message(import), "err") == 0);
  assert(sass_import_set_error_message_borrow(import, message, sizeof(message)) == SASS_CONTENT_OK);
  message[0] = 'y'; assert(strcmp(sass_import_get_error_message(import), "xrr") == 0);
  assert(sass_import_set_error_message_take(import, buffer(bad, sizeof(bad), &releases)) == SASS_CONTENT_EMBEDDED_NUL);
  assert(releases.calls == 0 && strcmp(sass_import_get_error_message(import), "xrr") == 0);
  assert(sass_import_set_error_message_take(import, buffer(message, sizeof(message), &releases)) == SASS_CONTENT_OK);
  assert(releases.calls == 1 && strcmp(sass_import_get_error_message(import), "yrr") == 0);
  assert(sass_import_set_error_message_copy(import, NULL, 0) == SASS_CONTENT_OK && !sass_import_get_error_message(import));
  sass_delete_import(import);
}
#define CHECK_VALUE(KIND, FIELD) do { \
  struct SassValue* v = NULL; char bytes[] = {'a','b'}; char bad[] = {'x',0,'y'}; \
  struct releases record = {0, NULL, 0}; \
  assert(sass_make_##KIND##_copy(bytes, 2, &v) == SASS_CONTENT_OK); \
  bytes[0] = 'c'; assert(strcmp(sass_##KIND##_get_##FIELD(v), "ab") == 0); \
  assert(sass_##KIND##_set_##FIELD##_copy(v, bytes, 2) == SASS_CONTENT_OK); \
  assert(sass_##KIND##_set_##FIELD##_borrow(v, bytes, 2) == SASS_CONTENT_OK); \
  bytes[0] = 'd'; assert(strcmp(sass_##KIND##_get_##FIELD(v), "cb") == 0); \
  assert(sass_##KIND##_set_##FIELD##_take(v, buffer(bad, 3, &record)) == SASS_CONTENT_EMBEDDED_NUL && record.calls == 0); \
  assert(sass_##KIND##_set_##FIELD##_take(v, buffer(bytes, 2, &record)) == SASS_CONTENT_OK && record.calls == 1); \
  assert(strcmp(sass_##KIND##_get_##FIELD(v), "db") == 0); sass_delete_value(v); \
  assert(sass_make_##KIND##_borrow(bytes, 2, &v) == SASS_CONTENT_OK); sass_delete_value(v); \
  assert(sass_make_##KIND##_take(buffer(bytes, 2, &record), &v) == SASS_CONTENT_OK && record.calls == 2); sass_delete_value(v); \
  assert(sass_make_##KIND##_take(buffer(bad, 3, &record), &v) == SASS_CONTENT_EMBEDDED_NUL && record.calls == 2 && !v); \
} while (0)
static void values(void)
{
  struct SassValue* value = NULL; char text[] = {'a','b'}; char bad[] = {'x',0,'y'};
  struct releases record = {0, NULL, 0}; char* owned;
  assert(sass_make_string_copy(text, 2, true, &value) == SASS_CONTENT_OK);
  text[0] = 'c'; assert(strcmp(sass_string_get_value(value), "ab") == 0);
  assert(sass_string_set_value_copy(value, text, 2) == SASS_CONTENT_OK);
  assert(sass_string_set_value_borrow(value, text, 2) == SASS_CONTENT_OK);
  text[0] = 'd'; assert(strcmp(sass_string_get_value(value), "cb") == 0);
  assert(sass_string_set_value_take(value, buffer(bad, 3, &record)) == SASS_CONTENT_EMBEDDED_NUL && record.calls == 0);
  assert(sass_string_set_value_take(value, buffer(text, 2, &record)) == SASS_CONTENT_OK && record.calls == 1);
  assert(strcmp(sass_string_get_value(value), "db") == 0); sass_delete_value(value);
  assert(sass_make_string_borrow(text, 2, false, &value) == SASS_CONTENT_OK); sass_delete_value(value);
  assert(sass_make_string_take(buffer(text, 2, &record), true, &value) == SASS_CONTENT_OK && record.calls == 2); sass_delete_value(value);
  assert(sass_make_string_take(buffer(bad, 3, &record), true, &value) == SASS_CONTENT_EMBEDDED_NUL && record.calls == 2 && !value);
  owned = (char*)sass_alloc_memory(2); assert(owned); memcpy(owned, "ok", 2);
  { struct SassBuffer default_owned = {owned, 2, NULL, NULL};
    assert(sass_make_string_take(default_owned, false, &value) == SASS_CONTENT_OK); }
  assert(strcmp(sass_string_get_value(value), "ok") == 0);
  assert(sass_error_set_message_copy(value, text, 2) == SASS_CONTENT_INVALID_ARGUMENT);
  sass_delete_value(value);
  CHECK_VALUE(error, message);
  CHECK_VALUE(warning, message);
}
int main(void)
{
  TEST_BEGIN(); TEST_RUN(content_imports()); TEST_RUN(source_map_length_and_lifetime()); TEST_RUN(import_error_content()); TEST_RUN(values()); return TEST_END();
}
