/* SPDX-License-Identifier: MIT */
#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#endif
#include "terminal.hpp"
#include <sass.h>
#include "hrx_filesystem.hpp"
#include "progress.hpp"
#include "text_diff.hpp"
#include <iomanip>
#include <algorithm>
#include <climits>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <list>
#include <memory>
#include <cstring>
#include <map>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
#include <process.h>
#include <io.h>
#else
#include <dirent.h>
#include <sys/wait.h>
#include <signal.h>
#include <pthread.h>
#endif

namespace {
using namespace SassProgress;

struct Archive {
  std::string path;
  std::string physical_dir;
  SassHrx* hrx;
  std::map<std::string, std::string> files;
  ~Archive() { sass_hrx_delete(hrx); }
};
struct Options {
  int precision;
  SassOutputStyle style;
  bool skip, version_skip, todo, warning_todo;
  Options() : precision(10), style(SASS_STYLE_EXPANDED), skip(false), version_skip(false), todo(false), warning_todo(false) {}
};
enum TodoMode { DEFAULT_TODO, RUN_TODO, PROBE_TODO };
struct Case { Archive* archive; std::string dir, input; Options options; std::string unsupported; TodoMode mode; Case() : mode(DEFAULT_TODO) {} };
struct Result { std::string name, detail; enum Kind { PASS, FAIL, SKIP, UNSUPPORTED, TODO } kind; };
const unsigned int CASE_STARTED = Result::TODO + 1;

bool read_file(const std::string& path, std::string& content)
{
#ifdef _WIN32
  std::wstring name = hrx_fs::wide(path);
  FILE* input = name.empty() ? NULL : _wfopen(name.c_str(), L"rb");
#else
  FILE* input = std::fopen(path.c_str(), "rb");
#endif
  if (!input) return false;
  content.clear();
  char buffer[8192];
  size_t count;
  bool ok = true;
  const size_t max_file = 64u * 1024u * 1024u;
  while ((count = std::fread(buffer, 1, sizeof(buffer), input)) != 0) {
    if (count > max_file - content.size()) { ok = false; break; }
    content.append(buffer, count);
  }
  if (std::ferror(input)) ok = false;
  if (std::fclose(input) != 0) ok = false;
  return ok;
}
int file_exists(const std::string& path)
{
#ifdef _WIN32
  std::wstring name = hrx_fs::wide(path);
  DWORD attrs = name.empty() ? INVALID_FILE_ATTRIBUTES : GetFileAttributesW(name.c_str());
  if (attrs != INVALID_FILE_ATTRIBUTES) return 1;
  DWORD error = GetLastError();
  return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? 0 : -1;
#else
  struct stat st;
  if (stat(path.c_str(), &st) == 0) return 1;
  return errno == ENOENT ? 0 : -1;
#endif
}
struct DirItem { std::string name; bool directory; };
bool list_dir(const std::string& path, std::vector<DirItem>& items, std::string& error)
{
#ifdef _WIN32
  std::wstring pattern = hrx_fs::wide(path + "/*");
  WIN32_FIND_DATAW data;
  HANDLE h = pattern.empty() ? INVALID_HANDLE_VALUE : FindFirstFileW(pattern.c_str(), &data);
  if (h == INVALID_HANDLE_VALUE) { error = "cannot enumerate " + path; return false; }
  do {
    if (data.cFileName[0] == L'.') continue;
    int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, data.cFileName, -1, NULL, 0, NULL, NULL);
    if (!n) { error = "cannot convert directory entry in " + path; FindClose(h); return false; }
    std::vector<char> name(static_cast<size_t>(n));
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, data.cFileName, -1, &name[0], n, NULL, NULL);
    if (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) { error = "reparse point in spec tree: " + path + "/" + &name[0]; FindClose(h); return false; }
    items.push_back(DirItem{&name[0], (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0});
  } while (FindNextFileW(h, &data));
  DWORD last = GetLastError();
  FindClose(h);
  if (last != ERROR_NO_MORE_FILES) { error = "cannot enumerate " + path; return false; }
#else
  DIR* dir = opendir(path.c_str());
  if (!dir) { error = "cannot enumerate " + path; return false; }
  errno = 0;
  while (struct dirent* entry = readdir(dir)) {
    if (entry->d_name[0] == '.') continue;
    struct stat st;
    std::string name(entry->d_name);
    if (lstat((path + "/" + name).c_str(), &st) != 0 || S_ISLNK(st.st_mode)) { error = "cannot inspect entry or symlink: " + path + "/" + name; closedir(dir); return false; }
    if (S_ISDIR(st.st_mode) || S_ISREG(st.st_mode)) items.push_back(DirItem{name, S_ISDIR(st.st_mode)});
    else { error = "unsupported entry: " + path + "/" + name; closedir(dir); return false; }
    errno = 0;
  }
  int status = errno;
  closedir(dir);
  if (status) { error = "cannot enumerate " + path; return false; }
#endif
  std::sort(items.begin(), items.end(), [](const DirItem& a, const DirItem& b) { return a.name < b.name; });
  return true;
}
std::string absolute_path(std::string path)
{
  std::replace(path.begin(), path.end(), '\\', '/');
  if (path.empty() || !(path[0] == '/' || (path.size() > 2 && path[1] == ':' && path[2] == '/'))) {
    std::vector<char> cwd(1024);
    while (true) {
#ifdef _WIN32
      if (_getcwd(&cwd[0], static_cast<int>(cwd.size()))) break;
#else
      if (getcwd(&cwd[0], cwd.size())) break;
#endif
      if (errno != ERANGE || cwd.size() > 1024 * 1024) return std::string();
      cwd.resize(cwd.size() * 2);
    }
    std::string base(&cwd[0]);
    std::replace(base.begin(), base.end(), '\\', '/');
    path = base + "/" + path;
  }
  std::string prefix;
  size_t start;
  if (path.size() > 2 && path[1] == ':') { prefix = path.substr(0, 3); start = 3; }
  else if (path.size() > 1 && path[0] == '/' && path[1] == '/') { prefix = "//"; start = 2; }
  else { prefix = "/"; start = 1; }
  std::vector<std::string> components;
  while (start <= path.size()) {
    size_t end = path.find('/', start);
    if (end == std::string::npos) end = path.size();
    std::string component = path.substr(start, end - start);
    if (component == "..") { if (!components.empty()) components.pop_back(); }
    else if (!component.empty() && component != ".") components.push_back(component);
    if (end == path.size()) break;
    start = end + 1;
  }
  for (size_t i = 0; i < components.size(); ++i) {
    if (prefix.back() != '/') prefix += '/';
    prefix += components[i];
  }
  return prefix;
}

std::string trim(std::string s)
{
  size_t first = s.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) return std::string();
  return s.substr(first, s.find_last_not_of(" \t\r\n") - first + 1);
}
bool ends(const std::string& s, const std::string& suffix)
{ return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0; }
std::string normalized_text(std::string s)
{
  size_t write = 0;
  for (size_t read = 0; read < s.size(); ++read) {
    if (s[read] == '\r' && read + 1 < s.size() && s[read + 1] == '\n') continue;
    s[write++] = s[read];
  }
  while (write && s[write - 1] == '\n') --write;
  s.resize(write);
  return s;
}
std::string normalized_diagnostic(std::string s, const std::string& work, const std::string& virtual_root)
{
  s = normalized_text(s);
  // Replace only the work-root spelling; global slash conversion would corrupt CSS escapes in diagnostics.
  std::string paths[2] = {work, work};
  std::replace(paths[0].begin(), paths[0].end(), '\\', '/');
  std::replace(paths[1].begin(), paths[1].end(), '/', '\\');
  for (size_t i = 0; i < 2; ++i) {
    if (paths[i].empty() || s.find(paths[i]) == std::string::npos) continue;
    std::string rewritten;
    rewritten.reserve(s.size());
    size_t start = 0, pos;
    while ((pos = s.find(paths[i], start)) != std::string::npos) {
      rewritten.append(s, start, pos - start);
      size_t end = pos + paths[i].size();
      const char before = rewritten.empty() ? '\0' : rewritten[rewritten.size() - 1];
      const bool bad_before = (before >= 'a' && before <= 'z') || (before >= 'A' && before <= 'Z') ||
        (before >= '0' && before <= '9') || before == '_' || before == '-' ||
        before == '.' || before == '/' || before == '\\';
      const bool bad_after = end < s.size() && s[end] != '/' && s[end] != '\\' && s[end] != ':' && s[end] != '\n' && s[end] != ' ';
      if (bad_before || bad_after) rewritten.append(s, pos, paths[i].size());
      else rewritten += virtual_root;
      start = end;
    }
    rewritten.append(s, start, std::string::npos);
    s.swap(rewritten);
  }
  return s;
}
// Parse the supported single-line YAML subset without treating comments as data.
bool yaml_parts(const std::string& text, char delimiter, std::vector<std::string>& parts)
{
  size_t start = 0;
  char quote = 0;
  for (size_t i = 0; i < text.size(); ++i) {
    char c = text[i];
    if (quote) {
      if (quote == '"' && c == '\\') { if (++i == text.size()) return false; }
      else if (c == quote) {
        if (quote == '\'' && i + 1 < text.size() && text[i + 1] == '\'') ++i;
        else quote = 0;
      }
    } else if ((c == '\'' || c == '"') &&
               (i == start || text[i - 1] == ' ' || text[i - 1] == '\t' ||
                text[i - 1] == '[' || text[i - 1] == ':')) quote = c;
    else if (c == '#' && (i == 0 || text[i - 1] == ' ' || text[i - 1] == '\t')) {
      parts.push_back(trim(text.substr(start, i - start))); return true;
    } else if (delimiter && c == delimiter) {
      parts.push_back(trim(text.substr(start, i - start))); start = i + 1;
    }
  }
  if (quote) return false;
  parts.push_back(trim(text.substr(start)));
  return true;
}
bool yaml_codepoint(std::string& value, unsigned int code)
{
  if (code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff)) return false;
  if (code < 0x80) value += static_cast<char>(code);
  else if (code < 0x800) {
    value += static_cast<char>(0xc0 | (code >> 6));
    value += static_cast<char>(0x80 | (code & 0x3f));
  } else if (code < 0x10000) {
    value += static_cast<char>(0xe0 | (code >> 12));
    value += static_cast<char>(0x80 | ((code >> 6) & 0x3f));
    value += static_cast<char>(0x80 | (code & 0x3f));
  } else {
    value += static_cast<char>(0xf0 | (code >> 18));
    value += static_cast<char>(0x80 | ((code >> 12) & 0x3f));
    value += static_cast<char>(0x80 | ((code >> 6) & 0x3f));
    value += static_cast<char>(0x80 | (code & 0x3f));
  }
  return true;
}
bool yaml_string(const std::string& token, std::string& value)
{
  value.clear();
  if (token.empty()) return false;
  if (token[0] == '\'' || token[0] == '"') {
    char quote = token[0];
    if (token.size() < 2 || token[token.size() - 1] != quote) return false;
    for (size_t i = 1; i + 1 < token.size(); ++i) {
      char c = token[i];
      if (quote == '\'' && c == '\'') {
        if (i + 2 >= token.size() || token[i + 1] != '\'') return false;
        ++i;
      } else if (quote == '"' && c == '\\') {
        if (++i + 1 >= token.size()) return false;
        c = token[i];
        unsigned int code = 0;
        if (c == 'x' || c == 'u' || c == 'U') {
          const size_t digits = c == 'x' ? 2 : c == 'u' ? 4 : 8;
          if (digits >= token.size() - i - 1) return false;
          for (size_t j = 0; j < digits; ++j) {
            char hex = token[++i];
            unsigned int n = hex >= '0' && hex <= '9' ? hex - '0' :
              hex >= 'a' && hex <= 'f' ? hex - 'a' + 10 :
              hex >= 'A' && hex <= 'F' ? hex - 'A' + 10 : 16;
            if (n == 16 || code > 0x10ffffu / 16) return false;
            code = code * 16 + n;
          }
        } else {
          switch (c) {
            case '0': code = 0; break; case 'a': code = 7; break;
            case 'b': code = 8; break; case 't': case '\t': code = 9; break;
            case 'n': code = 10; break; case 'v': code = 11; break;
            case 'f': code = 12; break; case 'r': code = 13; break;
            case 'e': code = 27; break; case ' ': code = 32; break;
            case '"': code = 34; break; case '/': code = 47; break;
            case '\\': code = 92; break; case 'N': code = 0x85; break;
            case '_': code = 0xa0; break; case 'L': code = 0x2028; break;
            case 'P': code = 0x2029; break; default: return false;
          }
        }
        if (!yaml_codepoint(value, code)) return false;
        continue;
      } else if (c == quote) return false;
      value += c;
    }
    return true;
  }
  // Reject YAML collections, tags, aliases and non-string scalars in this subset.
  if (token.find_first_of("[]{}\"'") != std::string::npos ||
      token[0] == '&' || token[0] == '*' || token[0] == '!' || token[0] == '|' || token[0] == '>' ||
      token == "null" || token == "Null" || token == "NULL" || token == "~" ||
      token == "true" || token == "True" || token == "TRUE" ||
      token == "false" || token == "False" || token == "FALSE") return false;
  for (size_t i = 0; i < token.size(); ++i)
    if (token[i] == ':' && (i + 1 == token.size() || token[i + 1] == ' ' || token[i + 1] == '\t')) return false;
  size_t numeric = token[0] == '+' || token[0] == '-' ? 1 : 0;
  if (numeric < token.size() && ((token[numeric] >= '0' && token[numeric] <= '9') ||
      (token[numeric] == '.' && numeric + 1 < token.size() &&
       ((token[numeric + 1] >= '0' && token[numeric + 1] <= '9') ||
        token[numeric + 1] == 'i' || token[numeric + 1] == 'I' ||
        token[numeric + 1] == 'n' || token[numeric + 1] == 'N')))) return false;
  value = token;
  return true;
}
bool option_sequence_item(const std::string& token, const std::string& key, Options& out)
{
  std::string value;
  if (!yaml_string(token, value)) return false;
  // Upstream uses case-sensitive String.includes on each YAML sequence item.
  if (value.find("libsass") != std::string::npos) {
    if (key == "warning_todo") out.warning_todo = true;
    else if (key == "todo") out.todo = true;
    else out.skip = true;
  }
  return true;
}
/* Deliberately support only the common scalar and sequence subset of YAML.
 * Unknown constructs are reported instead of being silently ignored. */
bool options(const std::string& text, Options& out, std::string& error)
{
  std::istringstream input(text);
  std::string line, sequence;
  while (std::getline(input, line)) {
    std::vector<std::string> uncommented;
    if (!yaml_parts(line, 0, uncommented)) { error = "unsupported YAML: " + line; return false; }
    line = uncommented[0];
    if (line.empty() || line == "---" || line == "{}") continue;
    if (line.size() > 2 && line[0] == '-' && (line[1] == ' ' || line[1] == '\t')) {
      if (sequence.empty() || !option_sequence_item(trim(line.substr(2)), sequence, out)) {
        error = "unsupported YAML sequence: " + line; return false;
      }
      continue;
    }
    if (line[0] != ':') { error = "unsupported YAML: " + line; return false; }
    size_t sep = line.find(':', 1);
    if (sep == std::string::npos) { error = "invalid YAML: " + line; return false; }
    std::string key = line.substr(1, sep - 1), value = trim(line.substr(sep + 1));
    sequence.clear();
    if (key == "todo" || key == "ignore_for" || key == "warning_todo") {
      if (value.empty()) sequence = key;
      else if (value.size() >= 2 && value[0] == '[' && value[value.size() - 1] == ']') {
        std::vector<std::string> items;
        if (!yaml_parts(value.substr(1, value.size() - 2), ',', items)) { error = "unsupported YAML sequence: " + line; return false; }
        for (size_t i = 0; i < items.size(); ++i) {
          if (items[i].empty() && (items.size() == 1 || i + 1 == items.size())) continue;
          if (!option_sequence_item(items[i], key, out)) { error = "unsupported YAML sequence: " + line; return false; }
        }
      } else { error = "unsupported YAML sequence: " + line; return false; }
    } else if (key == "precision") {
      errno = 0;
      char* end = NULL; long n = std::strtol(value.c_str(), &end, 10);
      if (value.empty() || *end || errno == ERANGE || n < INT_MIN || n > INT_MAX) { error = "invalid precision: " + value; return false; }
      out.precision = static_cast<int>(n);
    } else if (key == "output_style") {
      std::string style;
      if (!yaml_string(value, style)) { error = "invalid output style: " + value; return false; }
      if (style == "expanded") out.style = SASS_STYLE_EXPANDED;
      else if (style == "compressed") out.style = SASS_STYLE_COMPRESSED;
      else if (style == "nested") out.style = SASS_STYLE_NESTED;
      else if (style == "compact") out.style = SASS_STYLE_COMPACT;
      else { error = "invalid output style: " + value; return false; }
    } else if (key == "start_version") {
      char* end = NULL; double version = std::strtod(value.c_str(), &end);
      if (value.empty() || *end) { error = "invalid version: " + value; return false; }
      out.version_skip = version > 3.4;
    } else { error = "unsupported option: " + key; return false; }
  }
  return true;
}
const std::string* find(const Archive& archive, const std::string& path)
{
  std::map<std::string, std::string>::const_iterator it = archive.files.find(path);
  return it == archive.files.end() ? NULL : &it->second;
}
enum SpecCategory { REGULAR_SPEC, WARNING_SPEC, ERROR_SPEC };
SpecCategory spec_category(const Case& test)
{
  const std::string prefix = test.dir.empty() ? "" : test.dir + "/";
  const Archive& archive = *test.archive;
  const bool output_override = find(archive, prefix + "output-libsass.css") != NULL;
  const bool error_override = !output_override && find(archive, prefix + "error-libsass") != NULL;
  if (error_override || (!output_override && !find(archive, prefix + "output.css") && find(archive, prefix + "error")))
    return ERROR_SPEC;
  const std::string* warning = find(archive, prefix + "warning-libsass");
  if (!warning) warning = find(archive, prefix + "warning");
  return warning && !normalized_text(*warning).empty() ? WARNING_SPEC : REGULAR_SPEC;
}
std::string make_name(const std::string& archive, const std::string& dir)
{ return archive + (dir.empty() ? "" : ":" + dir); }
struct Selected { std::string path; bool physical; };
bool discover(const std::string& root, const std::string& relative,
              std::vector<Selected>& selected, std::string& error)
{
  std::vector<DirItem> entries;
  if (!list_dir(root + (relative.empty() ? "" : "/" + relative), entries, error)) return false;
  bool input = false;
  for (size_t i = 0; i < entries.size(); ++i)
    if (!entries[i].directory && (entries[i].name == "input.scss" || entries[i].name == "input.sass")) input = true;
  if (input) selected.push_back(Selected{relative, true});
  for (size_t i = 0; i < entries.size(); ++i) {
    const std::string path = relative.empty() ? entries[i].name : relative + "/" + entries[i].name;
    if (entries[i].directory) {
      if (!discover(root, path, selected, error)) return false;
    } else if (ends(path, ".hrx")) selected.push_back(Selected{path, false});
  }
  return true;
}

bool inventory(const std::string& root, const std::string& relative, std::vector<std::string>& dirs,
               std::vector<std::string>& files, std::vector<std::string>& archives, std::string& error)
{
  std::vector<DirItem> entries;
  if (!list_dir(root + (relative.empty() ? "" : "/" + relative), entries, error)) return false;
  for (size_t i = 0; i < entries.size(); ++i) {
    std::string path = relative.empty() ? entries[i].name : relative + "/" + entries[i].name;
    if (dirs.size() + files.size() + archives.size() >= 1000000u) { error = "snapshot entry limit exceeded"; return false; }
    if (entries[i].directory) {
      dirs.push_back(path);
      if (!inventory(root, path, dirs, files, archives, error)) return false;
    } else if (ends(path, ".hrx")) archives.push_back(path);
    else files.push_back(path);
  }
  return true;
}

struct VfsFixture { std::string disk_path; };
struct ArchiveProvider { std::string disk_path; size_t length; uint64_t fingerprint; };
uint64_t fingerprint(const std::string& data) {
  uint64_t hash = UINT64_C(14695981039346656037);
  for (size_t i = 0; i < data.size(); ++i) {
    hash ^= static_cast<unsigned char>(data[i]); hash *= UINT64_C(1099511628211);
  }
  return hash;
}
SassVfsStatus ADDCALL reload_fixture_archive(void* opaque, SassHrx** out) {
  *out = NULL;
  try {
    ArchiveProvider* provider = static_cast<ArchiveProvider*>(opaque);
    std::string data;
    // Detect archive changes after the VFS has indexed its original contents.
    if (!read_file(provider->disk_path, data) || data.size() != provider->length ||
        fingerprint(data) != provider->fingerprint) return SASS_VFS_LOAD_FAILED;
    SassHrxStatus status = sass_hrx_parse_copy(data.data(), data.size(), out, NULL);
    if (status == SASS_HRX_OUT_OF_MEMORY) return SASS_VFS_OUT_OF_MEMORY;
    return status == SASS_HRX_OK ? SASS_VFS_OK : SASS_VFS_LOAD_FAILED;
  } catch (const std::bad_alloc&) { return SASS_VFS_OUT_OF_MEMORY; }
    catch (...) { return SASS_VFS_LOAD_FAILED; }
}
void ADDCALL destroy_fixture_archive(void* opaque) { delete static_cast<ArchiveProvider*>(opaque); }
enum SassVfsStatus ADDCALL load_fixture(void* opaque, SassVfsBuffer* buffer)
{
  VfsFixture* fixture = static_cast<VfsFixture*>(opaque);
  buffer->bytes = NULL; buffer->length = 0; buffer->release = NULL; buffer->release_cookie = NULL;
  try {
    std::string content;
    if (!read_file(fixture->disk_path, content)) return SASS_VFS_LOAD_FAILED;
    char* copy = static_cast<char*>(sass_alloc_memory(content.empty() ? 1 : content.size()));
    if (!copy) return SASS_VFS_OUT_OF_MEMORY;
    if (!content.empty()) std::memcpy(copy, content.data(), content.size());
    buffer->bytes = copy; buffer->length = content.size();
    return SASS_VFS_OK;
  } catch (const std::bad_alloc&) { return SASS_VFS_OUT_OF_MEMORY; }
    catch (...) { return SASS_VFS_LOAD_FAILED; }
}
struct FixtureVfs {
  SassVfs* vfs;
  // Registered callback cookies need stable addresses until the VFS is destroyed.
  std::list<VfsFixture> fixtures;
  FixtureVfs() : vfs(sass_vfs_create()) {
    if (vfs && sass_vfs_set_file_limit(vfs, 2048) != SASS_VFS_OK) { sass_vfs_delete(vfs); vfs = NULL; }
  }
  ~FixtureVfs() { sass_vfs_delete(vfs); }
  bool add(const std::string& path, const std::string& disk, std::string& error) {
    fixtures.push_back(VfsFixture{disk});
    SassVfsStatus status = sass_vfs_register(vfs, path.c_str(), &fixtures.back(), load_fixture);
    if (status != SASS_VFS_OK) { error = path + ": " + sass_vfs_get_status_message(status); return false; }
    return true;
  }
  bool initialize(const std::string& root, std::string& error) {
    if (!vfs) { error = "cannot allocate VFS"; return false; }
    std::vector<std::string> dirs, files, names;
    if (!inventory(root, "", dirs, files, names, error)) return false;
    for (size_t i = 0; i < files.size(); ++i)
      if (!add(root + "/" + files[i], root + "/" + files[i], error)) return false;
    for (size_t i = 0; i < names.size(); ++i) {
      std::string data;
      if (!read_file(root + "/" + names[i], data)) { error = "cannot read archive " + names[i]; return false; }
      SassHrx* archive = NULL; size_t offset = 0;
      SassHrxStatus status = sass_hrx_parse_copy(data.data(), data.size(), &archive, &offset);
      if (status != SASS_HRX_OK) {
        std::ostringstream msg; msg << names[i] << ": " << sass_hrx_get_status_message(status) << " at " << offset; error = msg.str(); return false;
      }
      for (size_t j = 0; j < sass_hrx_get_warning_count(archive); ++j)
        std::cerr << names[i] << ": duplicate HRX path '" << sass_hrx_get_warning_path(archive, j)
                  << "' at byte " << sass_hrx_get_warning_offset(archive, j) << "; last entry wins\n";
      std::unique_ptr<SassHrx, void(*)(SassHrx*)> owned(archive, sass_hrx_delete);
      std::unique_ptr<ArchiveProvider> provider(new ArchiveProvider{root + "/" + names[i], data.size(), fingerprint(data)});
      std::string base = root + "/" + names[i].substr(0, names[i].size() - 4);
      SassVfsStatus mounted = sass_vfs_mount_hrx(vfs, base.c_str(), NULL, archive, provider.get(), reload_fixture_archive, destroy_fixture_archive);
      if (mounted != SASS_VFS_OK) { error = base + ": " + sass_vfs_get_status_message(mounted); return false; }
      // A successful mount takes ownership of both the archive and its reload cookie.
      owned.release(); provider.release();
    }
    return true;
  }
};
bool vfs_text(SassVfs* vfs, const std::string& path, std::string& text, bool& present, std::string& error)
{
  SassVfsStatus status = sass_vfs_exists(vfs, path.c_str(), &present);
  if (status != SASS_VFS_OK) { error = path + ": " + sass_vfs_get_status_message(status); return false; }
  if (!present) return true;
  SassVfsView* view = NULL;
  status = sass_vfs_acquire(vfs, path.c_str(), &view);
  if (status != SASS_VFS_OK) { error = path + ": " + sass_vfs_get_status_message(status); return false; }
  struct Release { SassVfsView* view; ~Release() { sass_vfs_release(view); } } release{view};
  text.assign(sass_vfs_get_view_data(view), sass_vfs_get_view_length(view));
  return true;
}

bool split_expected_error(const std::string& fixture, std::string& warnings, std::string& error)
{
  warnings.clear(); error.clear();
  if (fixture.empty()) return true;
  size_t start = fixture.compare(0, 6, "Error:") == 0 ? 0 : fixture.find("\nError:");
  if (start == std::string::npos) return false;
  if (start) ++start;
  warnings.assign(fixture, 0, start);
  error.assign(fixture, start, std::string::npos);
  return true;
}

Result run_case(const Case& test, const std::string& spec_root, SassVfs* vfs, size_t columns = 80)
{
  Result r; r.name = make_name(test.archive->path, test.dir);
  if (!test.unsupported.empty()) { r.kind = Result::UNSUPPORTED; r.detail = test.unsupported; return r; }
  if (test.options.skip || test.options.version_skip) { r.kind = Result::SKIP; return r; }
  if (test.options.todo && test.mode == DEFAULT_TODO) { r.kind = Result::TODO; return r; }
  const std::string work = spec_root + (test.archive->path.empty() ? "" : "/" +
    (test.archive->physical_dir.empty() ? test.archive->path.substr(0, test.archive->path.size() - 4) : test.archive->path));
  SassCompiler* compiler = sass_make_compiler();
  const std::string case_root = work + (test.dir.empty() ? "" : "/" + test.dir);
  const std::string basename = test.input.substr(test.input.find_last_of('/') == std::string::npos ? 0 : test.input.find_last_of('/') + 1);
  SassImport* input = sass_make_file_import(basename.c_str());
  if (!compiler || !input) {
    if (input) sass_delete_import(input);
    if (compiler) sass_delete_compiler(compiler);
    r.kind = Result::FAIL; r.detail = "cannot allocate compiler or input";
  } else {
    if (sass_compiler_set_vfs(compiler, vfs) != SASS_VFS_OK) {
      sass_delete_import(input); sass_delete_compiler(compiler);
      r.kind = Result::FAIL; r.detail = "cannot attach VFS"; return r;
    }
    sass_compiler_set_suppress_stderr(compiler, true);
    sass_compiler_set_logger_colors(compiler, false);
    sass_compiler_set_logger_unicode(compiler, false);
    sass_compiler_set_precision(compiler, test.options.precision);
    sass_compiler_set_output_style(compiler, test.options.style);
    sass_compiler_set_work_directory(compiler, case_root.c_str());
    sass_compiler_add_include_paths(compiler, spec_root.c_str());
    sass_compiler_set_entry_point(compiler, input);
    sass_delete_import(input);
    sass_compiler_parse(compiler); sass_compiler_compile(compiler); sass_compiler_render(compiler);
    const bool failed = sass_compiler_get_status(compiler) != 0;
    const char* names[] = { "output-libsass.css", "error-libsass", "output.css", "error", "warning-libsass", "warning" };
    std::string values[6], read_error; bool present[6] = {false, false, false, false, false, false};
    for (size_t i = 0; i < 6; ++i) {
      if (!vfs_text(vfs, case_root + "/" + names[i], values[i], present[i], read_error)) {
        sass_delete_compiler(compiler); r.kind = Result::FAIL; r.detail = read_error; return r;
      }
    }
    if ((present[0] && present[1]) || (present[2] && present[3])) {
      r.kind = Result::FAIL;
      r.detail = present[0] && present[1] ? "conflicting output-libsass.css and error-libsass" : "conflicting output.css and error";
      sass_delete_compiler(compiler); return r;
    }
    const std::string* output = present[0] ? &values[0] : NULL;
    const std::string* expected_error = !output && present[1] ? &values[1] : NULL;
    if (!output && !expected_error && present[2]) output = &values[2];
    if (!output && !expected_error && present[3]) expected_error = &values[3];
    const std::string* warning = present[4] ? &values[4] : present[5] ? &values[5] : NULL;
    const std::string virtual_root = "/sass/spec/" + (test.archive->physical_dir.empty() ? test.archive->path.substr(0, test.archive->path.size() - 4) : test.archive->path);
    const char* actual_output = sass_compiler_get_output_string(compiler);
    const char* actual_warning = sass_compiler_get_warn_string(compiler);
    const SassError* e = sass_compiler_get_error(compiler);
    const char* actual_error = e ? sass_error_get_formatted(e) : NULL;
    std::string expected, actual, expected_warnings, actual_warnings, fixture_error;
    const char* mismatch = NULL;
    bool warning_mismatch = false;
    if (expected_error && !split_expected_error(*expected_error, expected_warnings, fixture_error)) {
      r.kind = Result::FAIL; r.detail = "malformed error fixture: missing column-zero Error:";
      sass_delete_compiler(compiler); return r;
    }
    if (!output && !expected_error) { r.kind = Result::FAIL; r.detail = "missing expected output or error"; }
    else if (failed != (expected_error != NULL)) { r.kind = Result::FAIL; r.detail = failed ? "unexpected compilation error" : "expected compilation error"; }
    else {
      if (failed) {
        expected = normalized_diagnostic(fixture_error, work, virtual_root);
        actual = normalized_diagnostic(actual_error ? actual_error : "", work, virtual_root);
        mismatch = "formatted error mismatch";
      } else {
        expected = normalized_text(*output);
        actual = normalized_text(actual_output ? actual_output : "");
        mismatch = "CSS mismatch";
      }
      if ((failed || expected == actual) && !(test.options.warning_todo && test.mode == DEFAULT_TODO)) {
        expected_warnings = normalized_diagnostic(failed ? expected_warnings : warning ? *warning : "", work, virtual_root);
        actual_warnings = normalized_diagnostic(actual_warning ? actual_warning : "", work, virtual_root);
        warning_mismatch = expected_warnings != actual_warnings;
      }
      r.kind = expected == actual && !warning_mismatch ? Result::PASS : Result::FAIL;
    }
    // Upstream probes the whole comparison, including CSS and errors, for warning todos.
    if (test.mode == PROBE_TODO && (test.options.todo || test.options.warning_todo)) {
      if (r.kind == Result::PASS) { r.kind = Result::FAIL; r.detail = "unnecessary todo: test unexpectedly passed"; }
      else if (test.options.todo) { r.kind = Result::TODO; r.detail.clear(); }
      else { r.kind = Result::PASS; r.detail.clear(); }
    } else if (r.kind == Result::FAIL && mismatch) {
      if (warning_mismatch) r.detail = "warning mismatch\n" + SassTextDiff::format(expected_warnings, actual_warnings, columns);
      if (expected != actual) {
        if (!r.detail.empty()) r.detail += "\n";
        r.detail += std::string(mismatch) + "\n" + SassTextDiff::format(expected, actual, columns);
      }
    }
    sass_delete_compiler(compiler);
  }
  return r;
}

bool case_executed(const Case& c) {
  return c.unsupported.empty() && !c.options.skip && !c.options.version_skip &&
    !(c.options.todo && c.mode == DEFAULT_TODO);
}

// Parent and workers are the same executable: strings are length-prefixed and bounded,
// so arbitrary diagnostic bytes cannot be mistaken for protocol boundaries.
bool write_number(FILE* f, unsigned int n) { return std::fwrite(&n, sizeof(n), 1, f) == 1; }
bool read_number(FILE* f, unsigned int& n) { return std::fread(&n, sizeof(n), 1, f) == 1; }
bool write_duration(FILE* f, uint64_t ns) { return std::fwrite(&ns, sizeof(ns), 1, f) == 1; }
bool read_duration(FILE* f, uint64_t& ns) { return std::fread(&ns, sizeof(ns), 1, f) == 1 && ns <= INT64_MAX; }
bool write_string(FILE* f, const std::string& s) {
  return s.size() <= 64u * 1024u * 1024u && write_number(f, static_cast<unsigned int>(s.size())) &&
    (s.empty() || std::fwrite(s.data(), 1, s.size(), f) == s.size());
}
bool read_string(FILE* f, std::string& s) {
  unsigned int n;
  if (!read_number(f, n) || n > 64u * 1024u * 1024u) return false;
  s.resize(n);
  return !n || std::fread(&s[0], 1, n, f) == n;
}
bool write_case(FILE* f, const Case& c) {
  return write_string(f, c.archive->path) && write_number(f, c.archive->physical_dir.empty() ? 0u : 1u) &&
      write_string(f, c.dir) && write_string(f, c.input) && write_string(f, c.unsupported) &&
      std::fwrite(&c.options.precision, sizeof(c.options.precision), 1, f) == 1 && write_number(f, static_cast<unsigned int>(c.options.style)) &&
      write_number(f, c.options.skip || c.options.version_skip ? 1u : 0u) && write_number(f, c.options.todo ? 1u : 0u) &&
      write_number(f, c.options.warning_todo ? 1u : 0u) && write_number(f, static_cast<unsigned int>(c.mode));
}
bool read_case(FILE* f, Case& c, Archive& archive) {
  unsigned int physical, style, skip, todo, warning, mode;
  archive.hrx = NULL; c.archive = &archive;
  if (!read_string(f, archive.path) || !read_number(f, physical) || !read_string(f, c.dir) || !read_string(f, c.input) ||
      !read_string(f, c.unsupported) || std::fread(&c.options.precision, sizeof(c.options.precision), 1, f) != 1 || !read_number(f, style) || !read_number(f, skip) || !read_number(f, todo) || !read_number(f, warning) || !read_number(f, mode)) return false;
  if (physical > 1 || skip > 1 || todo > 1 || warning > 1 || mode > PROBE_TODO || style > SASS_STYLE_COMPRESSED) return false;
  if (physical) archive.physical_dir = ".";
  c.options.style = static_cast<SassOutputStyle>(style);
  c.options.skip = skip != 0; c.options.todo = todo != 0; c.options.warning_todo = warning != 0;
  c.mode = static_cast<TodoMode>(mode);
  return true;
}
int worker_main(unsigned int index, unsigned int count) {
#ifdef _WIN32
  if (_setmode(_fileno(stdin), _O_BINARY) == -1 || _setmode(_fileno(stdout), _O_BINARY) == -1) return 1;
#endif
  FILE* in = stdin; FILE* out = stdout;
  unsigned int total = 0, columns = 0; std::string root, error;
  bool ok = read_string(in, root) && read_number(in, total) && total <= 1000000u &&
    read_number(in, columns) && columns >= 1 && columns <= 160;
  FixtureVfs fixtures;
  if (ok && !fixtures.initialize(root, error)) { std::cerr << error << "\n"; ok = false; }
  // Every worker consumes the same manifest, but runs only its modulo partition.
  for (unsigned int i = 0; ok && i < total; ++i) {
    Archive archive; Case c;
    unsigned int selected = 0;
    ok = read_case(in, c, archive) && read_number(in, selected) && selected <= 1;
    if (!ok || !selected || i % count != index) continue;
    ok = write_number(out, i) && write_number(out, CASE_STARTED) &&
      write_string(out, "") && std::fflush(out) == 0;
    if (!ok) break;
    Result r;
    const Clock::time_point case_start = Clock::now();
    try { r = run_case(c, root, fixtures.vfs, columns); }
    catch (const std::exception& e) { r.kind = Result::FAIL; r.detail = std::string("runner exception: ") + e.what(); }
    catch (...) { r.kind = Result::FAIL; r.detail = "unknown runner exception"; }
    uint64_t ns = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - case_start).count());
#ifdef SASS_SPEC_TESTING
    const char* timing_test = std::getenv("SASS_SPEC_TEST_WORKER");
    if (timing_test && std::string(timing_test) == "timing") ns = (static_cast<uint64_t>(i) + 1) * 100000000u;
#endif
    ok = write_number(out, i) && write_number(out, static_cast<unsigned int>(r.kind)) && write_string(out, r.detail) && write_duration(out, ns) && std::fflush(out) == 0;
  }
  return ok ? 0 : 1;
}
struct CommandLine {
  std::string root, filter, jobs_text, timeout_text, protocol_timeout_text;
  std::vector<std::string> paths;
  bool help, verbose, run_todo, probe_todo, protocol_timeout_set;
  CommandLine() : jobs_text("1"), timeout_text("30"), help(false), verbose(false), run_todo(false), probe_todo(false), protocol_timeout_set(false) {}
};
CommandLine* command_line = NULL;
void cli_root(SassGetOpt*, SassOptionValue v) { command_line->root = v.string ? v.string : ""; }
void cli_filter(SassGetOpt*, SassOptionValue v) { command_line->filter = v.string ? v.string : ""; }
void cli_jobs(SassGetOpt*, SassOptionValue v) { command_line->jobs_text = v.string ? v.string : ""; }
void cli_timeout(SassGetOpt*, SassOptionValue v) { command_line->timeout_text = v.string ? v.string : ""; }
void cli_protocol_timeout(SassGetOpt*, SassOptionValue v) { command_line->protocol_timeout_set = true; command_line->protocol_timeout_text = v.string ? v.string : ""; }
void cli_help(SassGetOpt*, SassOptionValue v) { command_line->help = v.boolean; }
void cli_verbose(SassGetOpt*, SassOptionValue v) { command_line->verbose = v.boolean; }
void cli_run_todo(SassGetOpt*, SassOptionValue v) { command_line->run_todo = v.boolean; }
void cli_probe_todo(SassGetOpt*, SassOptionValue v) { command_line->probe_todo = v.boolean; }
void cli_path(SassGetOpt*, const char* value) { command_line->paths.push_back(value); }

struct Child {
  FILE* input;
  FILE* output;
#ifdef _WIN32
  HANDLE process;
  Child() : input(NULL), output(NULL), process(NULL) {}
#else
  pid_t process;
  Child() : input(NULL), output(NULL), process(-1) {}
#endif
};

// Serialize pipe creation and process creation so another child cannot inherit
// an endpoint before its close-on-exec flag has been installed.
std::mutex spawn_mutex;

#ifndef _WIN32
bool pipe_endpoint(int& fd) {
  if (fd < 3) {
    int replacement = fcntl(fd, F_DUPFD, 3);
    if (replacement < 0) return false;
    close(fd); fd = replacement;
  }
  return fcntl(fd, F_SETFD, FD_CLOEXEC) == 0;
}
#endif

bool spawn_worker(const std::string& executable, unsigned int index, unsigned int count, Child& child) {
  std::ostringstream args; args << " --internal-worker " << index << " " << count;
  std::lock_guard<std::mutex> lock(spawn_mutex);
#ifdef _WIN32
  HANDLE in_read = NULL, in_write = NULL, out_read = NULL, out_write = NULL, err = NULL;
  SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
  PROCESS_INFORMATION pi = {};
  STARTUPINFOEXW si = {};
  si.StartupInfo.cb = sizeof(si); si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  SIZE_T bytes = 0;
  InitializeProcThreadAttributeList(NULL, 1, 0, &bytes);
  std::vector<unsigned char> storage(bytes);
  bool initialized = false, started = false;
  std::vector<wchar_t> path(32768);
  DWORD len = GetModuleFileNameW(NULL, &path[0], static_cast<DWORD>(path.size()));
  HANDLE parent_err = GetStdHandle(STD_ERROR_HANDLE);
  if (len && len < path.size() && CreatePipe(&in_read, &in_write, &sa, 0) &&
      CreatePipe(&out_read, &out_write, &sa, 0) &&
      SetHandleInformation(in_write, HANDLE_FLAG_INHERIT, 0) &&
      SetHandleInformation(out_read, HANDLE_FLAG_INHERIT, 0) &&
      DuplicateHandle(GetCurrentProcess(), parent_err, GetCurrentProcess(), &err, 0, TRUE, DUPLICATE_SAME_ACCESS) && bytes) {
    si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(&storage[0]);
    initialized = InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &bytes) != FALSE;
    // Restrict inheritance to this child's endpoints, so other pipes can reach EOF.
    HANDLE inherited[] = { in_read, out_write, err };
    si.StartupInfo.hStdInput = in_read; si.StartupInfo.hStdOutput = out_write; si.StartupInfo.hStdError = err;
    std::string narrow = args.str();
    std::wstring command = L"\"" + std::wstring(&path[0]) + L"\"" + std::wstring(narrow.begin(), narrow.end());
    std::vector<wchar_t> mutable_command(command.begin(), command.end()); mutable_command.push_back(0);
    if (initialized && UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherited, sizeof(inherited), NULL, NULL))
      started = CreateProcessW(&path[0], &mutable_command[0], NULL, NULL, TRUE, EXTENDED_STARTUPINFO_PRESENT, NULL, NULL, &si.StartupInfo, &pi) != FALSE;
  }
  if (initialized) DeleteProcThreadAttributeList(si.lpAttributeList);
  if (in_read) CloseHandle(in_read);
  if (out_write) CloseHandle(out_write);
  if (err) CloseHandle(err);
  if (!started) { if (in_write) CloseHandle(in_write); if (out_read) CloseHandle(out_read); return false; }
  CloseHandle(pi.hThread); child.process = pi.hProcess;
  int wi = _open_osfhandle(reinterpret_cast<intptr_t>(in_write), _O_BINARY | _O_WRONLY);
  int ri = _open_osfhandle(reinterpret_cast<intptr_t>(out_read), _O_BINARY | _O_RDONLY);
  if (wi < 0) CloseHandle(in_write); else { child.input = _fdopen(wi, "wb"); if (!child.input) _close(wi); }
  if (ri < 0) CloseHandle(out_read); else { child.output = _fdopen(ri, "rb"); if (!child.output) _close(ri); }
  (void)executable;
#else
  int input[2] = { -1, -1 }, output[2] = { -1, -1 };
  bool ok = pipe(input) == 0 && pipe(output) == 0;
  for (int k = 0; ok && k < 2; ++k)
    ok = pipe_endpoint(input[k]) && pipe_endpoint(output[k]);
  std::ostringstream i, n; i << index; n << count;
  std::string it = i.str(), nt = n.str();
  pid_t pid = ok ? fork() : -1;
  if (pid == 0) {
    if (dup2(input[0], STDIN_FILENO) < 0 || dup2(output[1], STDOUT_FILENO) < 0) _exit(127);
    close(input[0]); close(input[1]); close(output[0]); close(output[1]);
    execlp(executable.c_str(), executable.c_str(), "--internal-worker", it.c_str(), nt.c_str(), static_cast<char*>(NULL));
    _exit(127);
  }
  if (input[0] >= 0) close(input[0]);
  if (output[1] >= 0) close(output[1]);
  if (pid < 0) { if (input[1] >= 0) close(input[1]); if (output[0] >= 0) close(output[0]); return false; }
  child.process = pid;
  child.input = fdopen(input[1], "wb"); if (!child.input) close(input[1]);
  child.output = fdopen(output[0], "rb"); if (!child.output) close(output[0]);
#endif
  return true;
}
#ifdef SASS_SPEC_TESTING
bool test_capture_cli = false;
bool test_force_terminal = false;
std::string test_timing_text;
unsigned int test_diff_columns = 0;
unsigned int test_case_milliseconds = 1000;
unsigned int test_protocol_milliseconds = 30000;
bool test_fail_watchdog = false;
#endif
std::chrono::milliseconds case_timeout_duration(unsigned int seconds) {
#ifdef SASS_SPEC_TESTING
  return std::chrono::milliseconds(static_cast<int64_t>(seconds) * test_case_milliseconds);
#else
  return std::chrono::milliseconds(static_cast<int64_t>(seconds) * 1000);
#endif
}
#ifndef _WIN32
bool block_writer_sigpipe() {
  sigset_t blocked;
  sigemptyset(&blocked); sigaddset(&blocked, SIGPIPE);
  return pthread_sigmask(SIG_BLOCK, &blocked, NULL) == 0;
}
#endif
bool terminate_worker(Child& child) {
#ifdef _WIN32
  return TerminateProcess(child.process, 1) != FALSE ||
    WaitForSingleObject(child.process, 0) == WAIT_OBJECT_0;
#else
  int result;
  do { result = kill(child.process, SIGKILL); } while (result < 0 && errno == EINTR);
  return result == 0 || errno == ESRCH;
#endif
}
// Called under the watchdog mutex, so a reaped PID cannot be signalled later.
bool poll_worker(Child& child, int& result) {
#ifdef _WIN32
  DWORD wait = WaitForSingleObject(child.process, 0), status = 1;
  if (wait == WAIT_TIMEOUT) return false;
  if (wait != WAIT_OBJECT_0 || !GetExitCodeProcess(child.process, &status)) status = 1;
  CloseHandle(child.process); result = static_cast<int>(status); return true;
#else
  int status = 0;
  pid_t r = waitpid(child.process, &status, WNOHANG);
  if (r == 0 || (r < 0 && errno == EINTR)) return false;
  result = r > 0 && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  return true;
#endif
}

}

int main(int argc, char** argv)
{
  if (argc == 4 && std::string(argv[1]) == "--internal-worker") {
    char* end1 = NULL; char* end2 = NULL;
    unsigned long index = std::strtoul(argv[2], &end1, 10), count = std::strtoul(argv[3], &end2, 10);
    if (*end1 || *end2 || count == 0 || count > 256 || index >= count) return 2;
    return worker_main(static_cast<unsigned int>(index), static_cast<unsigned int>(count));
  }
  const Clock::time_point started = Clock::now();
  const char* configured_root = std::getenv("SASS_SPEC_PATH");
  CommandLine cli;
  cli.root = configured_root && *configured_root ? std::string(configured_root) + "/spec" : "sass-spec/spec";
  command_line = &cli;
  SassCompiler* parser_compiler = sass_make_compiler();
  if (!parser_compiler) { std::cerr << "cannot create option parser\n"; return 2; }
  sass_compiler_set_suppress_stderr(parser_compiler, true);
  sass_compiler_set_logger_colors(parser_compiler, false);
  sass_compiler_set_logger_unicode(parser_compiler, false);
  SassGetOpt* parser = sass_make_getopt(parser_compiler);
  if (!parser) { sass_delete_compiler(parser_compiler); return 2; }
  sass_getopt_register_option(parser, 'h', "help", "Show this help.", true, NULL, false, NULL, NULL, cli_help);
  sass_getopt_register_option(parser, 'v', "verbose", "Print every case; disable progress.", true, NULL, false, NULL, NULL, cli_verbose);
  sass_getopt_register_option(parser, 0, "run-todo", "Run todos as ordinary tests, including warning checks.", true, NULL, false, NULL, NULL, cli_run_todo);
  sass_getopt_register_option(parser, 0, "probe-todo", "Report unexpectedly passing todos; tolerate expected failures.", true, NULL, false, NULL, NULL, cli_probe_todo);
  sass_getopt_register_option(parser, 'j', "jobs", "Maximum isolated workers (1-256).", false, "N", false, NULL, NULL, cli_jobs);
  sass_getopt_register_option(parser, 0, "timeout", "Seconds per case (default 30; 0 disables case timeout).", false, "SECONDS", false, NULL, NULL, cli_timeout);
  sass_getopt_register_option(parser, 0, "protocol-timeout", "Worker protocol inactivity limit in seconds (default 30; must be positive).", false, "SECONDS", false, NULL, NULL, cli_protocol_timeout);
  sass_getopt_register_option(parser, 'r', "root", "Spec root directory.", false, "DIR", false, NULL, NULL, cli_root);
  sass_getopt_register_option(parser, 'f', "filter", "Case-sensitive substring of case name.", false, "TEXT", false, NULL, NULL, cli_filter);
  for (int i = 1; i < argc; ++i) sass_getopt_register_argument(parser, true, "PATH", cli_path);
  int end_options = argc;
  for (int i = 1; i < argc; ++i) {
    if (std::string(argv[i]) == "--") { end_options = i; break; }
    sass_getopt_parse(parser, argv[i]);
  }
  char* help = cli.help ? sass_getopt_get_help(parser) : NULL;
  sass_delete_getopt(parser);
  if (sass_compiler_get_status(parser_compiler)) {
    const SassError* error = sass_compiler_get_error(parser_compiler);
    std::cerr << (error && sass_error_get_formatted(error) ? sass_error_get_formatted(error) : "invalid options\n");
    if (help) sass_free_c_string(help);
    sass_delete_compiler(parser_compiler); command_line = NULL; return 2;
  }
  sass_delete_compiler(parser_compiler); command_line = NULL;
  for (int i = end_options + 1; i < argc; ++i) cli.paths.push_back(argv[i]);
  if (cli.help) {
    std::cout << "usage: test-specs [OPTIONS] [PATH ...]\n\n"
      << "Selection:\n"
      << "  [PATH ...] selects one or more directories or HRX archives under --root.\n"
      << "    Directories are searched recursively; paths are relative to --root.\n"
      << "    Root defaults to ./sass-spec/spec, or $SASS_SPEC_PATH/spec if set.\n"
      << "  --filter TEXT matches a case-sensitive substring of the full spec test name.\n"
      << "    With PATHs, filter only within those selections.\n"
      << "    Without PATHs, filter across the entire spec root.\n"
      << "  With neither PATHs nor --filter, run the entire spec root.\n\n"
      << "Options:\n"
      << "  Use -- to end option parsing.\n"
      << "  Worker startup and incomplete protocol records have a separate inactivity\n"
      << "    deadline, even when case timeouts are disabled.\n";
    if (help) {
      std::istringstream lines(help);
      std::string line;
      while (std::getline(lines, line)) std::cout << "  " << line << "\n";
      sass_free_c_string(help);
    }
    std::cout << "\nExamples:\n"
      << "  Run all cases, including todos, with 24 workers:\n"
      << "    test-specs --run-todo -j24\n"
      << "  Run a directory and an archive:\n"
      << "    test-specs directives/import core_functions/color/alpha.hrx\n"
      << "  Filter cases within the color directory:\n"
      << "    test-specs --filter \"alpha\" core_functions/color\n"
      << "  Probe todos matching a filter across the entire root:\n"
      << "    test-specs --probe-todo --filter=\"precision\"\n";
    return 0;
  }
  if (cli.run_todo && cli.probe_todo) { std::cerr << "--run-todo and --probe-todo conflict\n"; return 2; }
  char* end = NULL;
  long n = std::strtol(cli.jobs_text.c_str(), &end, 10);
  if (cli.jobs_text.empty() || *end || n < 1 || n > 256) { std::cerr << "--jobs must be an integer from 1 to 256\n"; return 2; }
  unsigned int jobs = static_cast<unsigned int>(n);
  unsigned int timeout = 0;
  if (cli.timeout_text.empty()) { std::cerr << "--timeout must be a non-negative integer number of seconds\n"; return 2; }
  for (size_t i = 0; i < cli.timeout_text.size(); ++i) {
    char c = cli.timeout_text[i];
    if (c < '0' || c > '9' || timeout > (static_cast<unsigned int>(INT_MAX) - static_cast<unsigned int>(c - '0')) / 10) {
      std::cerr << "--timeout must be a non-negative integer number of seconds\n"; return 2;
    }
    timeout = timeout * 10 + static_cast<unsigned int>(c - '0');
  }
  unsigned int protocol_timeout = 30;
  if (cli.protocol_timeout_set) {
    if (cli.protocol_timeout_text.empty()) { std::cerr << "--protocol-timeout must be a positive integer number of seconds\n"; return 2; }
    protocol_timeout = 0;
    for (size_t i = 0; i < cli.protocol_timeout_text.size(); ++i) {
      char c = cli.protocol_timeout_text[i];
      if (c < '0' || c > '9' || protocol_timeout > (static_cast<unsigned int>(INT_MAX) - static_cast<unsigned int>(c - '0')) / 10) {
        std::cerr << "--protocol-timeout must be a positive integer number of seconds\n"; return 2;
      }
      protocol_timeout = protocol_timeout * 10 + static_cast<unsigned int>(c - '0');
    }
    if (!protocol_timeout) { std::cerr << "--protocol-timeout must be a positive integer number of seconds\n"; return 2; }
  }
  std::string root = absolute_path(cli.root), filter = cli.filter;
  std::vector<std::string> paths = cli.paths;
  if (root.empty()) { std::cerr << "cannot resolve spec root\n"; return 2; }
  if (paths.empty()) paths.push_back("");
  std::vector<Selected> selections;
  for (size_t i = 0; i < paths.size(); ++i) {
    std::string relative = paths[i]; std::replace(relative.begin(), relative.end(), '\\', '/');
    while (relative.compare(0, 2, "./") == 0) relative.erase(0, 2);
    while (!relative.empty() && relative[relative.size() - 1] == '/') relative.erase(relative.size() - 1);
    if (relative == ".") relative.clear();
    if ((!relative.empty() && relative[0] == '/') || relative.find(':') != std::string::npos || relative.find("../") != std::string::npos || relative == ".." || relative.find("//") != std::string::npos) {
      std::cerr << "path must be relative to root: " << relative << "\n"; return 2;
    }
    if (hrx_fs::real_directory(root + (relative.empty() ? "" : "/" + relative))) {
      std::string error;
      if (!discover(root, relative, selections, error)) { std::cerr << error << "\n"; return 2; }
    } else if (ends(relative, ".hrx")) selections.push_back(Selected{relative, false});
    else { std::cerr << "not an archive or directory: " << relative << "\n"; return 2; }
  }
  std::vector<Archive*> archives;
  std::vector<Case> cases;
  std::set<std::string> seen;
  for (size_t p = 0; p < selections.size(); ++p) {
    const std::string relative = selections[p].path;
    const bool physical = selections[p].physical;
    if (!seen.insert((physical ? "D:" : "A:") + relative).second) continue;
    Options inherited;
    std::string parent_error, current = root;
    const std::string ancestry = physical && !relative.empty() ? relative + "/" : relative;
    size_t pos = 0;
    while (true) {
      std::string metadata;
      const std::string option_path = current + "/options.yml";
      int exists = file_exists(option_path);
      if (exists > 0) {
        if (!read_file(option_path, metadata)) { parent_error = "cannot read " + option_path; break; }
        if (!options(metadata, inherited, parent_error)) { parent_error = option_path + ": " + parent_error; break; }
      } else if (exists < 0) { parent_error = "cannot inspect " + option_path; break; }
      size_t slash = ancestry.find('/', pos);
      if (slash == std::string::npos) break;
      current += "/" + ancestry.substr(pos, slash - pos);
      pos = slash + 1;
    }
    Archive* archive = new Archive; archive->hrx = NULL; archive->path = relative; archives.push_back(archive);
    if (physical) {
      archive->physical_dir = root + (relative.empty() ? "" : "/" + relative);
      const char* names[] = { "input.scss", "input.sass", "output-libsass.css", "output.css", "error-libsass", "error", "warning-libsass", "warning" };
      for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
        const std::string path = archive->physical_dir + "/" + names[i];
        int exists = file_exists(path);
        if (exists < 0) { std::cerr << "cannot inspect " << path << "\n"; return 2; }
        if (exists && !read_file(path, archive->files[names[i]])) { std::cerr << "cannot read " << path << "\n"; return 2; }
      }
    } else {
      std::string data;
      if (!read_file(root + "/" + relative, data)) { std::cerr << "cannot read " << relative << "\n"; return 2; }
      size_t offset = 0;
      SassHrxStatus status = sass_hrx_parse_copy(data.data(), data.size(), &archive->hrx, &offset);
      if (status != SASS_HRX_OK) { std::cerr << relative << ": " << sass_hrx_get_status_message(status) << " at " << offset << "\n"; return 2; }
      for (size_t i = 0; i < sass_hrx_get_warning_count(archive->hrx); ++i)
        std::cerr << relative << ": duplicate HRX path '" << sass_hrx_get_warning_path(archive->hrx, i)
                  << "' at byte " << sass_hrx_get_warning_offset(archive->hrx, i) << "; last entry wins\n";
      for (size_t i = 0; i < sass_hrx_get_count(archive->hrx); ++i) {
        size_t n = 0; const char* bytes = sass_hrx_get_content(archive->hrx, i, &n);
        if (bytes) archive->files[sass_hrx_get_path(archive->hrx, i)] = std::string(bytes, n);
      }
    }
    for (std::map<std::string, std::string>::const_iterator it = archive->files.begin(); it != archive->files.end(); ++it) {
      const std::string& input = it->first;
      if (!(input == "input.scss" || input == "input.sass" || ends(input, "/input.scss") || ends(input, "/input.sass"))) continue;
      size_t slash = input.find_last_of('/');
      std::string dir = slash == std::string::npos ? "" : input.substr(0, slash);
      if (ends(input, "input.sass") && find(*archive, (dir.empty() ? "" : dir + "/") + "input.scss")) continue;
      if (!filter.empty() && make_name(relative, dir).find(filter) == std::string::npos) continue;
      Case c; c.archive = archive; c.dir = dir; c.input = input;
      c.options = inherited; c.unsupported = parent_error;
      c.mode = cli.run_todo ? RUN_TODO : cli.probe_todo ? PROBE_TODO : DEFAULT_TODO;
      std::string parent;
      const std::string* opt = find(*archive, "options.yml");
      if (opt && c.unsupported.empty()) options(*opt, c.options, c.unsupported);
      while (c.unsupported.empty() && parent != dir) {
        size_t next = dir.find('/', parent.empty() ? 0 : parent.size() + 1);
        parent = next == std::string::npos ? dir : dir.substr(0, next);
        opt = find(*archive, parent + "/options.yml");
        if (opt && !options(*opt, c.options, c.unsupported)) break;
      }
      cases.push_back(c);
    }
  }
  std::vector<std::string> snapshot_dirs, snapshot_files, snapshot_archives;
  std::string snapshot_error;
  if (!inventory(root, "", snapshot_dirs, snapshot_files, snapshot_archives, snapshot_error)) {
    std::cerr << snapshot_error << "\n"; return 2;
  }
  if (cases.size() > 1000000u) { std::cerr << "too many cases\n"; return 2; }
  // Keep received results if a worker crashes; unreturned cases remain failures.
  std::vector<Result> results(cases.size());
  for (size_t i = 0; i < cases.size(); ++i) {
    results[i].name = make_name(cases[i].archive->path, cases[i].dir);
    results[i].kind = Result::FAIL; results[i].detail = "worker did not return a result";
  }
  jobs = static_cast<unsigned int>((std::min)(static_cast<size_t>(jobs), cases.size()));
  bool terminal =
#ifdef _WIN32
    _isatty(_fileno(stdout)) != 0;
#else
    isatty(fileno(stdout)) != 0;
#endif
#ifdef SASS_SPEC_TESTING
  if (test_capture_cli) terminal = test_force_terminal;
#endif
  unsigned int diff_columns = static_cast<unsigned int>(SassTextDiff::display_width(terminal, terminal ? Terminal::getColumns() : 0));
#ifdef SASS_SPEC_TESTING
  if (test_diff_columns) diff_columns = test_diff_columns;
#endif
  std::mutex result_mutex;
  std::vector<bool> received(cases.size(), false);
  size_t completed = 0, progress_failed = 0, progress_unsupported = 0, previous_width = 0;
  TimingStats timing;
  std::vector<size_t> running(jobs, cases.size());
  std::condition_variable progress_changed;
  bool progress_done = false;
  std::string progress_current;
  const auto show_progress = [&](const std::string& current) {
    if (cli.verbose || !terminal) return;
    progress_current = current;
    const Clock::duration elapsed = Clock::now() - started;
#ifdef SASS_SPEC_TESTING
    const size_t width = progress_width(test_force_terminal ? 80 : Terminal::getColumns());
#else
    const size_t width = progress_width(Terminal::getColumns());
#endif
    const std::string line = progress_line(completed, cases.size(), progress_failed + progress_unsupported,
      elapsed_text(elapsed, 1), current, width, progress_done ? ' ' : progress_spinner(elapsed));
    std::cout << "\r" << line << std::string((std::min)(previous_width, width) > line.size()
      ? (std::min)(previous_width, width) - line.size() : 0, ' ') << std::flush;
    previous_width = line.size();
  };
  std::vector<std::thread> workers;
  std::vector<int> statuses(jobs, -1);
  std::vector<int> errors(jobs, 0);
  bool launch_error = false;
  std::thread progress;
  try {
    workers.reserve(jobs);
    if (!cli.verbose && terminal && jobs) {
      progress = std::thread([&]() {
        std::unique_lock<std::mutex> lock(result_mutex);
        while (!progress_changed.wait_for(lock, std::chrono::milliseconds(100), [&]() { return progress_done; }))
          show_progress(progress_current);
      });
    }
    for (unsigned int j = 0; j < jobs; ++j) workers.push_back(std::thread([&, j]() {
      // A replacement worker receives the same manifest with already completed cases masked out.
      std::vector<bool> done(cases.size(), false);
      unsigned int startup_stalls = 0;
      while (true) {
        Child child;
        if (!spawn_worker(argv[0], j, jobs, child)) { errors[j] = 1; return; }
        std::mutex watch_mutex;
        std::condition_variable watch_changed;
        bool watch_done = false, killed = false, case_expired = false, partial = false;
        bool termination_error = false;
        size_t active = cases.size();
        Clock::time_point activity = Clock::now(), case_started = activity, case_stopped = activity;
#ifdef SASS_SPEC_TESTING
        const std::chrono::milliseconds protocol_limit(!cli.protocol_timeout_set ? test_protocol_milliseconds : static_cast<int64_t>(protocol_timeout) * 1000);
#else
        const std::chrono::seconds protocol_limit(protocol_timeout);
#endif
        const std::chrono::milliseconds watch_interval(50);
        const std::chrono::milliseconds case_limit = case_timeout_duration(timeout);
        std::thread watchdog;
        try {
#ifdef SASS_SPEC_TESTING
        if (test_fail_watchdog) throw std::runtime_error("injected watchdog failure");
#endif
        watchdog = std::thread([&]() {
          std::unique_lock<std::mutex> lock(watch_mutex);
          while (!watch_done) {
            Clock::time_point now = Clock::now();
            const bool expired_case = active != cases.size() && timeout &&
              now - case_started >= case_limit;
            const bool expired_protocol = (active == cases.size() || partial) && now - activity >= protocol_limit;
            if (!killed && (expired_case || expired_protocol)) {
              if (terminate_worker(child)) { killed = true; case_expired = expired_case; case_stopped = Clock::now(); }
              else if (!termination_error) {
                termination_error = true;
                std::cerr << "worker " << j << ": cannot terminate process; retrying\n";
              }
            }
            watch_changed.wait_for(lock, watch_interval);
          }
        });
        } catch (const std::exception& e) {
          std::cerr << "worker " << j << ": cannot create watchdog: " << e.what() << "\n";
          if (child.input) std::fclose(child.input);
          if (child.output) std::fclose(child.output);
          bool reported = false;
          while (!terminate_worker(child)) {
            if (!reported) { std::cerr << "worker " << j << ": cannot terminate process; retrying\n"; reported = true; }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
          }
          while (!poll_worker(child, statuses[j])) std::this_thread::sleep_for(std::chrono::milliseconds(50));
          errors[j] = 1; return;
        }
        bool write_ok = false;
        std::thread writer;
        try {
          if (child.input) {
            writer = std::thread([&]() {
#ifndef _WIN32
              // SIGPIPE from this thread's pipe writes is discarded when the thread exits.
              if (!block_writer_sigpipe()) {
                std::fclose(child.input); return;
              }
#endif
              write_ok = write_string(child.input, root) && write_number(child.input, static_cast<unsigned int>(cases.size())) &&
                write_number(child.input, diff_columns);
              for (size_t i = 0; write_ok && i < cases.size(); ++i)
                write_ok = write_case(child.input, cases[i]) && write_number(child.input, done[i] ? 0u : 1u);
              if (std::fclose(child.input) != 0) write_ok = false;
            });
          }
        } catch (const std::exception&) { if (child.input) std::fclose(child.input); child.input = NULL; }
        bool read_ok = child.output != NULL;
        while (read_ok) {
          int first = std::fgetc(child.output);
          if (first == EOF) { if (std::ferror(child.output)) read_ok = false; break; }
          {
            std::lock_guard<std::mutex> lock(watch_mutex);
            partial = true; activity = Clock::now();
          }
          if (std::ungetc(first, child.output) == EOF) { read_ok = false; break; }
          unsigned int index, kind; std::string detail; uint64_t ns = 0;
          if (!read_number(child.output, index) || !read_number(child.output, kind) ||
              index >= cases.size() || index % jobs != j || kind > CASE_STARTED || !read_string(child.output, detail) ||
              (kind != CASE_STARTED && !read_duration(child.output, ns))) {
            read_ok = false; break;
          }
          std::lock_guard<std::mutex> lock(result_mutex);
          std::lock_guard<std::mutex> watch_lock(watch_mutex);
          if (killed) break;
          if (active != cases.size() && timeout && Clock::now() - case_started >= case_limit) {
            if (terminate_worker(child)) { killed = true; case_expired = true; case_stopped = Clock::now(); }
            else if (!termination_error) {
              termination_error = true;
              std::cerr << "worker " << j << ": cannot terminate process; retrying\n";
            }
            break;
          }
          partial = false; activity = Clock::now();
          if (received[index]) { read_ok = false; break; }
          if (kind == CASE_STARTED) {
            if (running[j] != cases.size() || !detail.empty()) { read_ok = false; break; }
            running[j] = index;
            active = index; case_started = Clock::now();
            show_progress(results[index].name);
            continue;
          }
          if (running[j] != cases.size() && running[j] != index) { read_ok = false; break; }
          running[j] = cases.size();
          active = cases.size(); activity = Clock::now();
          received[index] = true; results[index].kind = static_cast<Result::Kind>(kind); results[index].detail.swap(detail);
          if (case_executed(cases[index])) timing.add(std::chrono::nanoseconds(static_cast<int64_t>(ns)));
          ++completed;
          if (kind == Result::FAIL) ++progress_failed;
          else if (kind == Result::UNSUPPORTED) ++progress_unsupported;
          std::string current;
          for (size_t k = 0; k < running.size(); ++k)
            if (running[k] != cases.size()) { current = results[running[k]].name; break; }
          show_progress(current);
        }
        {
          std::lock_guard<std::mutex> lock(watch_mutex);
          // EOF, a malformed record, or a blocked writer must not defeat the protocol deadline.
          partial = true; activity = Clock::now();
          if (active != cases.size()) read_ok = false;
        }
        if (child.output && std::fclose(child.output) != 0) read_ok = false;
        if (writer.joinable()) writer.join();
        // A worker can close its pipes and still hang; keep the watchdog alive until reaped.
        while (true) {
          std::unique_lock<std::mutex> lock(watch_mutex);
          if (poll_worker(child, statuses[j])) { watch_done = true; watch_changed.notify_one(); break; }
          watch_changed.wait_for(lock, watch_interval);
        }
        watchdog.join();
        size_t timed_out = cases.size();
        {
          std::lock_guard<std::mutex> lock(result_mutex);
          if (killed && running[j] != cases.size()) {
            timed_out = running[j];
            results[timed_out].kind = Result::FAIL;
            results[timed_out].detail = case_expired ? "case timed out after " + std::to_string(timeout) + " seconds" : "worker protocol timed out";
            if (case_executed(cases[timed_out])) timing.add(case_stopped - case_started);
            received[timed_out] = true; ++completed; ++progress_failed;
          }
          running[j] = cases.size();
          for (size_t i = j; i < cases.size(); i += jobs) done[i] = received[i];
        }
        if (termination_error) errors[j] = 1;
        if (timed_out != cases.size()) {
          startup_stalls = 0;
          bool remaining = false;
          for (size_t i = j; i < cases.size(); i += jobs) if (!done[i]) { remaining = true; break; }
          if (remaining) continue;
          statuses[j] = 0;
          break;
        }
        if (killed && startup_stalls++ == 0) {
          bool remaining = false;
          for (size_t i = j; i < cases.size(); i += jobs) if (!done[i]) { remaining = true; break; }
          if (remaining) continue;
        }
        if (killed || termination_error || !read_ok || !write_ok) errors[j] = 1;
        break;
      }
      }));
  } catch (const std::exception& e) { std::cerr << "cannot launch worker: " << e.what() << "\n"; launch_error = true; }
  for (size_t j = 0; j < workers.size(); ++j) workers[j].join();
  {
    std::lock_guard<std::mutex> lock(result_mutex);
    progress_done = true;
  }
  progress_changed.notify_one();
  if (progress.joinable()) progress.join();
  const Clock::duration run_elapsed = Clock::now() - started;
#ifdef SASS_SPEC_TESTING
  test_timing_text = timing.text();
#endif
  if (!cli.verbose && terminal && (completed || previous_width)) {
    show_progress(timing.text());
    std::cout << "\n";
  }
  for (unsigned int j = 0; j < jobs; ++j) {
    if (statuses[j] != 0 || errors[j]) {
      std::cerr << "worker " << j << " failed (status " << statuses[j] << ", " << (errors[j] ? "pipe or protocol error" : "process error") << ")\n";
      launch_error = true;
    }
  }
  size_t passed = 0, failed = 0, skipped = 0, unsupported = 0, todo = 0;
  size_t regular_specs = 0, warning_specs = 0, error_specs = 0;
  for (size_t i = 0; i < results.size(); ++i) {
    const SpecCategory category = spec_category(cases[i]);
    if (category == ERROR_SPEC) ++error_specs;
    else if (category == WARNING_SPEC) ++warning_specs;
    else ++regular_specs;
    const Result& r = results[i];
    const char* label = r.kind == Result::PASS ? "PASS" : r.kind == Result::FAIL ? "FAIL" : r.kind == Result::SKIP ? "SKIP" : r.kind == Result::TODO ? "TODO" : "UNSUPPORTED";
    if (r.kind == Result::PASS) ++passed; else if (r.kind == Result::FAIL) ++failed; else if (r.kind == Result::SKIP) ++skipped; else if (r.kind == Result::TODO) ++todo; else ++unsupported;
    if (cli.verbose || r.kind == Result::FAIL || r.kind == Result::UNSUPPORTED)
      std::cout << label << " " << r.name << (r.detail.empty() ? "" : ": " + r.detail) << "\n";
  }
  for (size_t i = 0; i < archives.size(); ++i) delete archives[i];
  std::cout << "cases=" << cases.size() << " pass=" << passed << " fail=" << failed << " skip=" << skipped << " unsupported=" << unsupported << " todo=" << todo
            << "\nregular=" << regular_specs << " warnings=" << warning_specs << " errors=" << error_specs
            << " elapsed=" << elapsed_text(run_elapsed, 3) << "\n";
  return launch_error || failed || unsupported || cases.empty() ? 1 : 0;
}
