#include "capi_sass.hpp"
#include "file.hpp"
#include "exceptions.hpp"
#include "logger.hpp"
#include "json.hpp"
#include "utf8/checked.h"
#include "source_map.hpp"
#include "sources.hpp"
#include "ast_values.hpp"

#include <cassert>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <iostream>

#if defined(_WIN32) && defined(TEST_RUNTIME_WIN_FAILURES)
namespace {
enum class Failure { none, cwd, read, short_read };
Failure failure = Failure::none;
unsigned failures = 0;
void* pending_buffer = nullptr;
unsigned freed_buffers = 0;
}

extern "C" {
extern BOOL (WINAPI* __real___imp_ReadFile)(HANDLE, LPVOID, DWORD, LPDWORD, LPOVERLAPPED);
extern wchar_t* (__cdecl* __real___imp__wgetcwd)(wchar_t*, int);
void __real_free(void*);
void __wrap_free(void* memory)
{
  if (memory && memory == pending_buffer) {
    pending_buffer = nullptr;
    ++freed_buffers;
  }
  __real_free(memory);
}
}

static BOOL WINAPI controlled_read(HANDLE file, LPVOID buffer, DWORD size,
  LPDWORD count, LPOVERLAPPED overlapped)
{
  const Failure requested = failure;
  if (requested == Failure::read || requested == Failure::short_read) {
    assert(pending_buffer == nullptr);
    pending_buffer = buffer;
  }
  if (requested == Failure::read) {
    failure = Failure::none;
    ++failures;
    *count = 0;
    SetLastError(ERROR_READ_FAULT);
    return FALSE;
  }
  const BOOL result = __real___imp_ReadFile(file, buffer, size, count, overlapped);
  if (requested == Failure::short_read) {
    assert(result && *count > 0);
    failure = Failure::none;
    ++failures;
    --*count;
  }
  return result;
}

static wchar_t* __cdecl controlled_cwd(wchar_t* buffer, int size)
{
  if (failure == Failure::cwd) {
    failure = Failure::none;
    ++failures;
    errno = ENOENT;
    return nullptr;
  }
  return __real___imp__wgetcwd(buffer, size);
}

extern "C" {
BOOL (WINAPI* __wrap___imp_ReadFile)(HANDLE, LPVOID, DWORD, LPDWORD, LPOVERLAPPED) = controlled_read;
wchar_t* (__cdecl* __wrap___imp__wgetcwd)(wchar_t*, int) = controlled_cwd;
}

static void check_file_failures()
{
  wchar_t directory[MAX_PATH];
  wchar_t filename[MAX_PATH];
  assert(GetTempPathW(MAX_PATH, directory) > 0);
  assert(GetTempFileNameW(directory, L"s95", 0, filename) != 0);
  HANDLE writer = CreateFileW(filename, GENERIC_WRITE, 0, nullptr,
    OPEN_EXISTING, FILE_ATTRIBUTE_TEMPORARY, nullptr);
  assert(writer != INVALID_HANDLE_VALUE);
  const char payload[] = "runtime file recovery\n";
  DWORD written = 0;
  assert(WriteFile(writer, payload, sizeof(payload) - 1, &written, nullptr));
  assert(written == sizeof(payload) - 1);
  assert(CloseHandle(writer));
  char utf8[MAX_PATH * 4];
  assert(WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, filename, -1,
    utf8, sizeof(utf8), nullptr, nullptr) > 0);
  const sass::string cwd = Sass::get_pwd();
  for (Failure requested : {Failure::read, Failure::short_read}) {
    const unsigned before = failures;
    const unsigned freed_before = freed_buffers;
    failure = requested;
    bool rejected = false;
    try {
      char* contents = Sass::File::slurp_file(utf8, cwd);
      sass_free_memory(contents);
    } catch (const Sass::Exception::OperationError& error) {
      rejected = std::strcmp(error.what(), "Could not read file") == 0;
    }
    failure = Failure::none;
    assert(failures == before + 1);
    assert(rejected);
    assert(pending_buffer == nullptr && freed_buffers == freed_before + 1);
    HANDLE exclusive = CreateFileW(filename, GENERIC_READ, 0, nullptr,
      OPEN_EXISTING, 0, nullptr);
    assert(exclusive != INVALID_HANDLE_VALUE);
    assert(CloseHandle(exclusive));
    char* contents = Sass::File::slurp_file(utf8, cwd);
    assert(contents && std::strcmp(contents, payload) == 0);
    sass_free_memory(contents);
  }
  assert(DeleteFileW(filename));

  const unsigned before = failures;
  failure = Failure::cwd;
  bool rejected = false;
  try { Sass::get_pwd(); }
  catch (const Sass::Exception::OperationError& error) {
    rejected = std::strcmp(error.what(), "cwd gone missing") == 0;
  }
  failure = Failure::none;
  assert(rejected && failures == before + 1);
  assert(Sass::get_pwd() == cwd);
}
#endif

static void check_warning_identifiers()
{
  Sass::Logger logger;
  const Sass::SourceSpan span = Sass::SourceSpan::internal32("runtime.scss");
  logger.addDeprecation(span, Sass::Logger::WARN_FEATURE_EXISTS,
    []() { return sass::string("feature check"); });
  logger.addDeprecation(span, Sass::Logger::WARN_MISPLACED_REST,
    []() { return sass::string("rest check"); });
  logger.addDeprecation(span, Sass::Logger::WARN_CAPI_FN,
    []() { return sass::string("callback check"); });
  const auto text = logger.logstrm.str();
  assert(text.find("DEPRECATION WARNING [feature-exists] on line 1, column 1 of sass://internal:\nfeature check\n") != sass::string::npos);
  assert(text.find("DEPRECATION WARNING [misplaced-rest] on line 1, column 1 of sass://internal:\nrest check\n") != sass::string::npos);
  assert(text.find("DEPRECATION WARNING on line 1, column 1 of sass://internal:\ncallback check\n") != sass::string::npos);
}

static void check_validation_failures()
{
  JsonNodeOwner object(json_mkobject());
  json_append_member(object.get(), "key", json_mknull());
  JsonNode* child = json_find_member(object.get(), "key");
  assert(child && child->key);
  child->key[0] = static_cast<char>(0x80);
  char message[256];
  assert(!json_check(object.get(), message));
  assert(std::strcmp(message, "key contains invalid UTF-8") == 0);
  child->key[0] = 'k';
  assert(json_check(object.get(), message));
  JsonNodeOwner text(json_mkstring("value"));
  assert(text && text->string_);
  char* contents = text->string_;
  text->string_ = nullptr;
  assert(!json_check(text.get(), message));
  assert(std::strcmp(message, "string_ is NULL") == 0);
  text->string_ = contents;
  assert(json_check(text.get(), message));
#ifdef _WIN32
  sass::cachemap::str<sass::string, bool> cache;
  const Sass::StringVector paths{sass::string(1, static_cast<char>(0x80))};
  bool rejected = false;
  try { Sass::File::find_file("entry.scss", Sass::get_pwd(), paths, cache); }
  catch (const utf8::invalid_utf8&) { rejected = true; }
  assert(rejected);
#endif
}

static void check_missing_source_remapping()
{
  using namespace Sass;
  SourceDataObj source = SASS_MEMORY_NEW(SourceString, "input.scss", sass::string("1"));
  source->setSrcIdx(7);
  Number node(SourceSpan(source), 1);
  SourceMap map;
  map.addOpenMapping(&node, false);
  STD_UNSORTED_STL_MAP<size_t, size_t> remap;
  bool rejected = false;
  try { map.render(remap); }
  catch (const std::out_of_range&) { rejected = true; }
  assert(rejected);
  remap[7] = 0;
  assert(map.render(remap) == "AAAA");

  OutputBuffer prefix(true);
  prefix.srcmap->append(Offset::init(1, 0));
  prefix.srcmap->addOpenMapping(&node, false);
  OutputBuffer inconsistent(true);
  inconsistent.srcmap->prepend(prefix);
  SourceMap checked;
  rejected = false;
  try { checked.prepend(inconsistent); }
  catch (const std::runtime_error& error) {
    rejected = std::strcmp(error.what(), "prepend sourcemap has illegal line") == 0;
  }
  assert(rejected && checked.render(remap).empty());
  inconsistent.buffer = "\n";
  inconsistent.srcmap->append(Offset::init(1, 0));
  checked.prepend(inconsistent);
  assert(checked.render(remap) == ";AAAA");
}

int main()
{
  TEST_BEGIN();
  TEST_CASE("runtime warnings retain their deprecation identifiers", [] {
    check_warning_identifiers();
  });
  TEST_CASE("runtime validators reject malformed JSON and UTF-8", [] {
    check_validation_failures();
  });
  TEST_CASE("source maps reject incomplete remapping and accept repaired input", [] {
    check_missing_source_remapping();
  });
#if defined(_WIN32) && defined(TEST_RUNTIME_WIN_FAILURES)
  TEST_CASE("Windows file operations recover from injected failures", [] {
    check_file_failures();
  });
#else
  std::cerr << "SKIP Windows file-operation failures: GNU import wrapping unavailable\n";
  TEST_CASE_SKIP("Windows file-operation failure injection is unavailable", [] {});
#endif
  return TEST_END();
}
