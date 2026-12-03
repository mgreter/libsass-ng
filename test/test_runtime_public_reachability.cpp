#include "json.hpp"
#include "unicode.hpp"
#include "terminal.hpp"
#include "sources.hpp"
#include "scanner_string.hpp"
#include "logger.hpp"
#include "exceptions.hpp"
#include "import.hpp"
#include "compiler.hpp"
#include "plugins.hpp"

#include <cassert>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <sstream>

#ifdef _WIN32
#include <winioctl.h>
#endif

static void check_json_validation()
{
  assert(!json_validate("\"\\u0000\""));
  JsonNodeOwner embedded_nul(json_decode("\"\\u0000\""));
  assert(!embedded_nul);
  JsonNodeOwner node(json_mkarray());
  node->children.head = node.get();
  node->children.tail = node.get();
  char message[256];
  assert(!json_check(node.get(), message));
  assert(std::strcmp(message, "node is its own child") == 0);
  node->children.head = nullptr;
  node->children.tail = nullptr;
#ifndef NDEBUG
  bool rejected = false;
  try {
    char* encoded = json_encode_string("\x80");
    std::free(encoded);
  } catch (const utf8::invalid_utf8&) {
    rejected = true;
  }
  assert(rejected);
#endif
}

static void check_source_and_scanner()
{
  using namespace Sass;
  Offset position;
  position.plus('\r', '\n');
  assert(position == Offset::init(0, 1));
  position.plus('\n');
  assert(position == Offset::init(1, 0));
  position.plus('\r', 'x');
  assert(position == Offset::init(2, 0));
  position.plus('x');
  assert(position == Offset::init(2, 1));
  Logger logger;
  SourceDataObj source = SASS_MEMORY_NEW(SourceString, "quote.scss", sass::string("x"));
  StringScanner scanner(logger, source);
  bool rejected = false;
  try { scanner.expectChar('"'); }
  catch (const Exception::ParserException& error) {
    rejected = sass::string(error.what()) == "expected \"\\\"\".";
  }
  assert(rejected);
  const sass::string cwd = get_pwd();
  const sass::string missing = File::join_paths(cwd, "missing-runtime-reachability.scss");
  ResolvedImport request(ImportRequest(missing, "", false), missing, SASS_IMPORT_SCSS);
  assert(File::read_import(request, cwd) == nullptr);
#ifdef _WIN32
  const sass::string root = "C:/";
#else
  const sass::string root = "/";
#endif
  assert(File::abs2rel(root + "x/a.scss", root + "a/b/../out.css", root) == "../x/a.scss");
  assert(File::abs2rel(root + "x/a.scss", root + "a/../out.css", root) == "x/a.scss");
  assert(File::abs2rel(root + "base/file", root + "base/..foo/", root) == "../file");
  assert(File::abs2rel(root + "base/..foo/file", root + "base/..foo/", root) == "file");
  assert(File::abs2rel(root + "base/sibling/file", root + "base/..foo/", root) == "../sibling/file");
  assert(File::abs2rel(root + "base/file", root + "base/../", root) == "file");
#ifdef _WIN32
  assert(File::abs2rel("C:/file", "C:/base/..foo/", "C:/") == "../../file");
  assert(File::abs2rel("D:/else/file", "C:/base/..foo/", "C:/") == "D:/else/file");
  assert(File::abs2rel("C:/base/file", "C:/base\\..foo\\", "C:/") == "../file");
#endif

  Compiler compiler;
  compiler.PWD = root;
  compiler.mapopt.path = root + "base/file.map";
  compiler.mapopt.origin = root + "base/..foo/";
  compiler.srcmap = sass_copy_string("{}");
  SourceMap sourceMap;
  char* footer = compiler.renderSrcMapLink(sourceMap);
  assert(footer && sass::string(footer) == "\n/*# sourceMappingURL=../file.map */");
  sass_free_c_string(footer);
}

#ifdef _WIN32
class ConsoleState {
  HANDLE output_ = GetStdHandle(STD_OUTPUT_HANDLE);
  HANDLE error_ = GetStdHandle(STD_ERROR_HANDLE);
  HANDLE buffer_ = INVALID_HANDLE_VALUE;
public:
  ConsoleState()
  {
    if (GetConsoleCP() != 0) {
      buffer_ = CreateConsoleScreenBuffer(GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, CONSOLE_TEXTMODE_BUFFER, nullptr);
    }
  }
  ~ConsoleState()
  {
    SetStdHandle(STD_OUTPUT_HANDLE, output_);
    SetStdHandle(STD_ERROR_HANDLE, error_);
    if (buffer_ != INVALID_HANDLE_VALUE) CloseHandle(buffer_);
  }
  HANDLE buffer() const { return buffer_; }
};

static void check_console()
{
  ConsoleState console;
  if (console.buffer() == INVALID_HANDLE_VALUE) {
    std::cerr << "SKIP console buffer unavailable\n";
    return;
  }
  assert(SetStdHandle(STD_OUTPUT_HANDLE, console.buffer()));
  assert(SetStdHandle(STD_ERROR_HANDLE, console.buffer()));
  CONSOLE_SCREEN_BUFFER_INFO info = {};
  assert(GetConsoleScreenBufferInfo(console.buffer(), &info));
  assert(Terminal::isConsoleAttached());
  assert(Terminal::isConsoleAttached(true));
  assert(Terminal::hasColorSupport());
  assert(Terminal::getColumns() == info.srWindow.Right - info.srWindow.Left + 1);
  assert(Terminal::getColumns(true) == info.srWindow.Right - info.srWindow.Left + 1);
  SMALL_RECT narrow = { 0, 0, 19, 0 };
  assert(SetConsoleWindowInfo(console.buffer(), TRUE, &narrow));
  assert(Terminal::getColumns() == 20);
  assert(Terminal::getColumns(true) == 20);
  assert(Terminal::hasUnicodeSupport() == (GetConsoleOutputCP() == CP_UTF8));
  std::ostringstream capture;
  std::streambuf* previous = std::cout.rdbuf(capture.rdbuf());
  Terminal::print("\x1b[x;xmA\x1b[34;3mB\x1b[0;0m");
  std::cout.rdbuf(previous);
  assert(capture.str() == "AB");
}

class SparseFile {
  wchar_t name_[MAX_PATH] = {};
  HANDLE handle_ = INVALID_HANDLE_VALUE;
public:
  SparseFile()
  {
    wchar_t temporary[MAX_PATH];
    const DWORD length = GetTempPathW(MAX_PATH, temporary);
    assert(length && length < MAX_PATH);
    assert(GetTempFileNameW(temporary, L"lsc", 0, name_));
    handle_ = CreateFileW(name_, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ,
      nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_TEMPORARY, nullptr);
    assert(handle_ != INVALID_HANDLE_VALUE);
  }
  ~SparseFile()
  {
    if (handle_ != INVALID_HANDLE_VALUE) CloseHandle(handle_);
    assert(DeleteFileW(name_));
  }
  bool resize()
  {
    DWORD returned = 0;
    if (!DeviceIoControl(handle_, FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &returned, nullptr))
      return false;
    LARGE_INTEGER size;
    size.QuadPart = MAXDWORD;
    assert(SetFilePointerEx(handle_, size, nullptr, FILE_BEGIN));
    assert(SetEndOfFile(handle_));
    assert(CloseHandle(handle_));
    handle_ = INVALID_HANDLE_VALUE;
    return true;
  }
  sass::string path() const { return Sass::Unicode::utf16to8(sass::wstring(name_)); }
};

class PluginDirectory {
  sass::wstring directory_;
  sass::wstring entry_;
  bool created_entry_ = false;
public:
  PluginDirectory()
  {
    wchar_t temporary[MAX_PATH];
    wchar_t name[MAX_PATH];
    const DWORD length = GetTempPathW(MAX_PATH, temporary);
    assert(length && length < MAX_PATH);
    assert(GetTempFileNameW(temporary, L"lsp", 0, name));
    assert(DeleteFileW(name));
    assert(CreateDirectoryW(name, nullptr));
    directory_ = name;
    entry_ = directory_ + L"\\" + static_cast<wchar_t>(0xD800) + L".dll";
    HANDLE handle = CreateFileW(entry_.c_str(), GENERIC_WRITE, 0, nullptr,
      CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY, nullptr);
    created_entry_ = handle != INVALID_HANDLE_VALUE;
    if (created_entry_) assert(CloseHandle(handle));
  }
  ~PluginDirectory()
  {
    if (created_entry_) assert(DeleteFileW(entry_.c_str()));
    assert(RemoveDirectoryW(directory_.c_str()));
  }
  bool created() const { return created_entry_; }
  sass::string path() const { return Sass::Unicode::utf16to8(directory_) + "/"; }
};

static void check_plugin_filename()
{
  PluginDirectory directory;
  if (!directory.created()) {
    std::cerr << "SKIP filesystem rejected an unpaired-surrogate filename\n";
    return;
  }
  Sass::Compiler compiler;
  Sass::Plugins plugins(compiler);
  std::ostringstream errors;
  std::streambuf* previous = std::cerr.rdbuf(errors.rdbuf());
  const size_t loaded = plugins.load_plugins(directory.path());
  std::cerr.rdbuf(previous);
  assert(loaded == 0);
  assert(errors.str() == "filename in plugin path has invalid utf8?\n");
}

static void check_sparse_file_limit()
{
  SparseFile file;
  if (!file.resize()) {
    std::cerr << "SKIP filesystem does not support sparse files\n";
    return;
  }
  bool rejected = false;
  try {
    char* content = Sass::File::slurp_file(file.path(), Sass::get_pwd());
    sass_free_memory(content);
  } catch (const Sass::Exception::OperationError& error) {
    rejected = sass::string(error.what()) == "File is too large";
  }
  assert(rejected);
}
#endif

int main()
{
  TEST_BEGIN();
  TEST_RUN(check_json_validation());
  TEST_RUN(check_source_and_scanner());
#ifdef _WIN32
  TEST_RUN_SKIP(check_console());
  TEST_RUN_SKIP(check_sparse_file_limit());
  TEST_RUN_SKIP(check_plugin_filename());
  TEST_CASE("UTF-16 conversion accepts and rejects expected scalars", [&] {
    const sass::wstring input = L"\u00e9\u20ac\U0001f600";
    assert(Sass::Unicode::utf16to8(input) == "\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80");
    bool rejected = false;
    try { Sass::Unicode::utf16to8(sass::wstring(1, static_cast<wchar_t>(0xD800))); }
    catch (const utf8::invalid_utf16&) { rejected = true; }
    assert(rejected);
  });
#endif
  return TEST_END();
}
