/* SPDX-License-Identifier: MIT */
#ifndef LIBSASS_TEST_CONTENT_HELPERS_H
#define LIBSASS_TEST_CONTENT_HELPERS_H
#include <sass.h>
#include <string.h>
static inline struct SassImport* test_content_import(const char* text, const char* path) {
  struct SassImport* out = NULL;
  sass_make_content_import_copy(text, text ? strlen(text) : 0, path, &out); return out;
}
static inline struct SassImport* test_owned_import(const char* path, const char* abs, char* source, char* map, enum SassImportSyntax syntax) {
  struct SassImport* out = NULL;
  struct SassBuffer s = { source, source ? strlen(source) : 0, NULL, NULL };
  struct SassBuffer m = { map, map ? strlen(map) : 0, NULL, NULL };
  if (sass_make_import_take(path, abs, s, m, syntax, &out) != SASS_CONTENT_OK) { sass_free_memory(source); sass_free_memory(map); }
  return out;
}
static inline struct SassValue* test_string(const char* text, bool quoted) {
  struct SassValue* out = NULL; sass_make_string_copy(text, text ? strlen(text) : 0, quoted, &out); return out;
}
static inline struct SassValue* test_error(const char* text) {
  struct SassValue* out = NULL; sass_make_error_copy(text, text ? strlen(text) : 0, &out); return out;
}
static inline struct SassValue* test_warning(const char* text) {
  struct SassValue* out = NULL; sass_make_warning_copy(text, text ? strlen(text) : 0, &out); return out;
}
static inline void test_import_error(struct SassImport* value, const char* text) { (void)sass_import_set_error_message_copy(value, text, text ? strlen(text) : 0); }
static inline void test_string_set(struct SassValue* value, const char* text) { (void)sass_string_set_value_copy(value, text, text ? strlen(text) : 0); }
static inline void test_error_set(struct SassValue* value, const char* text) { (void)sass_error_set_message_copy(value, text, text ? strlen(text) : 0); }
static inline void test_warning_set(struct SassValue* value, const char* text) { (void)sass_warning_set_message_copy(value, text, text ? strlen(text) : 0); }
#endif
