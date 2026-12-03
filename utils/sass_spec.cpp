/* SPDX-License-Identifier: MIT */
#include <sass.h>
#include "hrx_filesystem.hpp"
#include <algorithm>
#include <atomic>
#include <climits>
#include <chrono>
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
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
#include <process.h>
#include <io.h>
#else
#include <dirent.h>
#include <sys/wait.h>
#endif

namespace {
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
  bool skip, warning_todo;
  Options() : precision(10), style(SASS_STYLE_EXPANDED), skip(false), warning_todo(false) {}
};
struct Case { Archive* archive; std::string dir, input; Options options; std::string unsupported; };
struct Result { std::string name, detail; enum Kind { PASS, FAIL, SKIP, UNSUPPORTED } kind; };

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
std::string lower(std::string s)
{
  for (size_t i = 0; i < s.size(); ++i) if (s[i] >= 'A' && s[i] <= 'Z') s[i] += 'a' - 'A';
  return s;
}
std::string normalized_text(std::string s)
{
  size_t pos = 0;
  while ((pos = s.find("\r\n", pos)) != std::string::npos) s.erase(pos, 1);
  while (!s.empty() && s[s.size() - 1] == '\n') s.erase(s.size() - 1);
  return s;
}
std::string normalized_diagnostic(std::string s, const std::string& work, const std::string& virtual_root)
{
  s = normalized_text(s);
  std::string paths[2] = {work, work};
  std::replace(paths[0].begin(), paths[0].end(), '\\', '/');
  std::replace(paths[1].begin(), paths[1].end(), '/', '\\');
  for (size_t i = 0; i < 2; ++i) {
    size_t pos = 0;
    while (!paths[i].empty() && (pos = s.find(paths[i], pos)) != std::string::npos) {
      size_t end = pos + paths[i].size();
      if (pos > 0) {
        char before = s[pos - 1];
        if ((before >= 'a' && before <= 'z') || (before >= 'A' && before <= 'Z') ||
            (before >= '0' && before <= '9') || before == '_' || before == '-' ||
            before == '.' || before == '/' || before == '\\') { pos = end; continue; }
      }
      if (end < s.size() && s[end] != '/' && s[end] != '\\' && s[end] != ':' && s[end] != '\n' && s[end] != ' ') { pos = end; continue; }
      s.replace(pos, paths[i].size(), virtual_root);
      pos += virtual_root.size();
    }
  }
  return s;
}
/* Deliberately support only the common scalar and sequence subset of YAML.
 * Unknown constructs are reported instead of being silently ignored. */
bool options(const std::string& text, Options& out, std::string& error)
{
  std::istringstream input(text);
  std::string line, sequence;
  while (std::getline(input, line)) {
    line = trim(line);
    if (line.empty() || line == "---" || line == "{}" || line[0] == '#') continue;
    if (line.size() > 2 && line[0] == '-' && line[1] == ' ') {
      if (sequence.empty()) { error = "unexpected YAML sequence"; return false; }
      if (lower(line).find("libsass") != std::string::npos) {
        if (sequence == "warning_todo") out.warning_todo = true;
        else out.skip = true;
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
      else if (value[0] == '[' && value[value.size() - 1] == ']') {
        if (lower(value).find("libsass") != std::string::npos) {
          if (key == "warning_todo") out.warning_todo = true; else out.skip = true;
        }
      } else { error = "unsupported YAML sequence: " + line; return false; }
    } else if (key == "precision") {
      errno = 0;
      char* end = NULL; long n = std::strtol(value.c_str(), &end, 10);
      if (value.empty() || *end || errno == ERANGE || n < INT_MIN || n > INT_MAX) { error = "invalid precision: " + value; return false; }
      out.precision = static_cast<int>(n);
    } else if (key == "output_style") {
      if (value == "expanded") out.style = SASS_STYLE_EXPANDED;
      else if (value == "compressed") out.style = SASS_STYLE_COMPRESSED;
      else if (value == "nested") out.style = SASS_STYLE_NESTED;
      else if (value == "compact") out.style = SASS_STYLE_COMPACT;
      else { error = "invalid output style: " + value; return false; }
    } else if (key == "start_version") {
      char* end = NULL; double version = std::strtod(value.c_str(), &end);
      if (value.empty() || *end) { error = "invalid version: " + value; return false; }
      if (version > 3.4) out.skip = true;
    } else { error = "unsupported option: " + key; return false; }
  }
  return true;
}
const std::string* find(const Archive& archive, const std::string& path)
{
  std::map<std::string, std::string>::const_iterator it = archive.files.find(path);
  return it == archive.files.end() ? NULL : &it->second;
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
    if (!read_file(provider->disk_path, data) || data.size() != provider->length ||
        fingerprint(data) != provider->fingerprint) return SASS_VFS_LOAD_FAILED;
    SassHrxStatus status = sass_hrx_parse(data.data(), data.size(), out, NULL);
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
      SassHrxStatus status = sass_hrx_parse(data.data(), data.size(), &archive, &offset);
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

Result run_case(const Case& test, const std::string& spec_root, SassVfs* vfs)
{
  Result r; r.name = make_name(test.archive->path, test.dir);
  if (!test.unsupported.empty()) { r.kind = Result::UNSUPPORTED; r.detail = test.unsupported; return r; }
  if (test.options.skip) { r.kind = Result::SKIP; return r; }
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
    std::string complete_error = actual_warning ? actual_warning : "";
    if (actual_error) complete_error += actual_error;
    if (!output && !expected_error) { r.kind = Result::UNSUPPORTED; r.detail = "missing expected output or error"; }
    else if (failed != (expected_error != NULL)) { r.kind = Result::FAIL; r.detail = failed ? "unexpected compilation error" : "expected compilation error"; }
    else if (failed && normalized_diagnostic(complete_error, work, virtual_root) != normalized_diagnostic(*expected_error, work, virtual_root)) {
      r.kind = Result::FAIL; r.detail = "formatted error mismatch\nexpected:\n" + normalized_diagnostic(*expected_error, work, virtual_root) + "\nactual:\n" + normalized_diagnostic(complete_error, work, virtual_root);
    } else if (!failed && normalized_text(actual_output ? actual_output : "") != normalized_text(*output)) {
      r.kind = Result::FAIL; r.detail = "CSS mismatch\nexpected:\n" + normalized_text(*output) + "\nactual:\n" + normalized_text(actual_output ? actual_output : "");
    } else if (!failed && !test.options.warning_todo && normalized_diagnostic(actual_warning ? actual_warning : "", work, virtual_root) != normalized_diagnostic(warning ? *warning : "", work, virtual_root)) {
      r.kind = Result::FAIL; r.detail = "warning mismatch\nexpected:\n" + normalized_diagnostic(warning ? *warning : "", work, virtual_root) + "\nactual:\n" + normalized_diagnostic(actual_warning ? actual_warning : "", work, virtual_root);
    } else r.kind = Result::PASS;
    sass_delete_compiler(compiler);
  }
  return r;
}

bool write_number(FILE* f, unsigned int n) { return std::fwrite(&n, sizeof(n), 1, f) == 1; }
bool read_number(FILE* f, unsigned int& n) { return std::fread(&n, sizeof(n), 1, f) == 1; }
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
FILE* open_binary(const std::string& path, bool write) {
#ifdef _WIN32
  std::wstring name = hrx_fs::wide(path);
  return name.empty() ? NULL : _wfopen(name.c_str(), write ? L"wb" : L"rb");
#else
  return std::fopen(path.c_str(), write ? "wb" : "rb");
#endif
}
bool write_case(FILE* f, const Case& c) {
  return write_string(f, c.archive->path) && write_number(f, c.archive->physical_dir.empty() ? 0u : 1u) &&
      write_string(f, c.dir) && write_string(f, c.input) && write_string(f, c.unsupported) &&
      std::fwrite(&c.options.precision, sizeof(c.options.precision), 1, f) == 1 && write_number(f, static_cast<unsigned int>(c.options.style)) &&
      write_number(f, c.options.skip ? 1u : 0u) && write_number(f, c.options.warning_todo ? 1u : 0u);
}
bool read_case(FILE* f, Case& c, Archive& archive) {
  unsigned int physical, style, skip, warning;
  archive.hrx = NULL; c.archive = &archive;
  if (!read_string(f, archive.path) || !read_number(f, physical) || !read_string(f, c.dir) || !read_string(f, c.input) ||
      !read_string(f, c.unsupported) || std::fread(&c.options.precision, sizeof(c.options.precision), 1, f) != 1 || !read_number(f, style) || !read_number(f, skip) || !read_number(f, warning)) return false;
  if (physical) archive.physical_dir = ".";
  c.options.style = static_cast<SassOutputStyle>(style);
  c.options.skip = skip != 0; c.options.warning_todo = warning != 0;
  return true;
}
int worker_main(const std::string& work, unsigned int index, unsigned int count) {
  FILE* in = open_binary(work + "/manifest", false);
  std::ostringstream result_name; result_name << work << "/result-" << index;
  FILE* out = open_binary(result_name.str(), true);
  unsigned int total = 0; std::string root, error;
  bool ok = in && out && read_string(in, root) && read_number(in, total);
  FixtureVfs fixtures;
  if (ok && !fixtures.initialize(root, error)) { std::cerr << error << "\n"; ok = false; }
  for (unsigned int i = 0; ok && i < total; ++i) {
    Archive archive; Case c;
    ok = read_case(in, c, archive);
    if (!ok || i % count != index) continue;
    Result r;
    try { r = run_case(c, root, fixtures.vfs); }
    catch (const std::exception& e) { r.kind = Result::FAIL; r.detail = std::string("runner exception: ") + e.what(); }
    catch (...) { r.kind = Result::FAIL; r.detail = "unknown runner exception"; }
    ok = write_number(out, i) && write_number(out, static_cast<unsigned int>(r.kind)) && write_string(out, r.detail) && std::fflush(out) == 0;
  }
  if (in && std::fclose(in) != 0) ok = false;
  if (out && std::fclose(out) != 0) ok = false;
  return ok ? 0 : 1;
}
struct CommandLine {
  std::string root, work, filter, jobs_text;
  std::vector<std::string> paths;
  bool help, verbose;
  CommandLine() : jobs_text("1"), help(false), verbose(false) {}
};
CommandLine* command_line = NULL;
void cli_root(SassGetOpt*, SassOptionValue v) { command_line->root = v.string ? v.string : ""; }
void cli_work(SassGetOpt*, SassOptionValue v) { command_line->work = v.string ? v.string : ""; }
void cli_filter(SassGetOpt*, SassOptionValue v) { command_line->filter = v.string ? v.string : ""; }
void cli_jobs(SassGetOpt*, SassOptionValue v) { command_line->jobs_text = v.string ? v.string : ""; }
void cli_help(SassGetOpt*, SassOptionValue v) { command_line->help = v.boolean; }
void cli_verbose(SassGetOpt*, SassOptionValue v) { command_line->verbose = v.boolean; }
void cli_path(SassGetOpt*, const char* value) { command_line->paths.push_back(value); }

int spawn_worker(const std::string& executable, const std::string& work, unsigned int index, unsigned int count) {
  std::ostringstream i, n; i << index; n << count;
#ifdef _WIN32
  std::vector<wchar_t> path(32768);
  DWORD len = GetModuleFileNameW(NULL, &path[0], static_cast<DWORD>(path.size()));
  if (!len || len >= path.size()) return -1;
  std::wstring exe(&path[0]);
  std::wstring quoted_exe = L"\"" + exe + L"\"";
  std::wstring work_wide = hrx_fs::wide(work);
  if (work_wide.compare(0, 8, L"\\\\?\\UNC\\") == 0) work_wide = L"\\\\" + work_wide.substr(8);
  else if (work_wide.compare(0, 4, L"\\\\?\\") == 0) work_wide.erase(0, 4);
  std::wstring quoted_work = L"\"" + work_wide + L"\"";
  const std::string index_text = i.str(), count_text = n.str();
  std::wstring wi(index_text.begin(), index_text.end());
  std::wstring wn(count_text.begin(), count_text.end());
  const wchar_t* args[] = { quoted_exe.c_str(), L"--internal-worker", quoted_work.c_str(), wi.c_str(), wn.c_str(), NULL };
  (void)executable;
  return static_cast<int>(_wspawnv(_P_WAIT, exe.c_str(), args));
#else
  const std::string index_text = i.str(), count_text = n.str();
  pid_t pid = fork();
  if (pid < 0) return -1;
  if (!pid) { execlp(executable.c_str(), executable.c_str(), "--internal-worker", work.c_str(), index_text.c_str(), count_text.c_str(), static_cast<char*>(NULL)); _exit(127); }
  int status;
  while (waitpid(pid, &status, 0) < 0) { if (errno != EINTR) return -1; }
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
}
}

int main(int argc, char** argv)
{
  if (argc == 5 && std::string(argv[1]) == "--internal-worker") {
    char* end1 = NULL; char* end2 = NULL;
    unsigned long index = std::strtoul(argv[3], &end1, 10), count = std::strtoul(argv[4], &end2, 10);
    if (*end1 || *end2 || count == 0 || count > 256 || index >= count) return 2;
    return worker_main(argv[2], static_cast<unsigned int>(index), static_cast<unsigned int>(count));
  }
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
  sass_getopt_register_option(parser, 'j', "jobs", "Maximum isolated workers (1-256).", false, "N", false, NULL, NULL, cli_jobs);
  sass_getopt_register_option(parser, 'r', "root", "Spec root directory.", false, "DIR", false, NULL, NULL, cli_root);
  sass_getopt_register_option(parser, 'w', "work-dir", "New work directory, outside root (required).", false, "DIR", false, NULL, NULL, cli_work);
  sass_getopt_register_option(parser, 'f', "filter", "Literal substring of case name.", false, "TEXT", false, NULL, NULL, cli_filter);
  for (int i = 1; i < argc; ++i) sass_getopt_register_argument(parser, true, "PATH", cli_path);
  int end_options = argc;
  for (int i = 1; i < argc; ++i) {
    const std::string arg(argv[i]);
    if (arg == "--") { end_options = i; break; }
    if (arg.size() <= 2 || arg[0] != '-' || arg[1] == '-') {
      sass_getopt_parse(parser, argv[i]);
      continue;
    }
    // GetOpt doesn't consume attached short arguments; translate only known
    // flags and stop at the first option that takes a value.
    for (size_t j = 1; j < arg.size(); ++j) {
      const char option = arg[j];
      if (option == 'v' || option == 'h') {
        std::string short_option = "-"; short_option += option;
        sass_getopt_parse(parser, short_option.c_str());
      } else if (option == 'j' || option == 'r' || option == 'w' || option == 'f') {
        std::string short_option = "-"; short_option += option;
        if (j + 1 < arg.size()) {
          if (arg[j + 1] != '=') short_option += '=';
          short_option += arg.substr(j + 1);
        }
        sass_getopt_parse(parser, short_option.c_str());
        break;
      } else {
        const std::string unknown = "-" + arg.substr(j);
        sass_getopt_parse(parser, unknown.c_str());
        break;
      }
    }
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
    std::cout << "usage: sass-spec --work-dir NEW_DIR [OPTIONS] [PATH ... | FILTER]\n"
      << "PATH selects a directory or HRX archive relative to --root; a single\n"
      << "nonexistent PATH is a literal case-name filter, like the Perl runner.\n"
      << "Short options accept attached values (e.g. -j24); use -- to end options.\n"
      << "This runner does not implement Perl unpack flags.\n";
    if (help) { std::cout << help; sass_free_c_string(help); }
    return 0;
  }
  char* end = NULL;
  long n = std::strtol(cli.jobs_text.c_str(), &end, 10);
  if (cli.jobs_text.empty() || *end || n < 1 || n > 256) { std::cerr << "--jobs must be an integer from 1 to 256\n"; return 2; }
  unsigned int jobs = static_cast<unsigned int>(n);
  std::string root = cli.root, work = cli.work, filter = cli.filter;
  std::vector<std::string> paths = cli.paths;
  if (work.empty()) { std::cerr << "--work-dir is required; see --help\n"; return 2; }
  root = absolute_path(root);
  work = absolute_path(work);
  if (root.empty() || work.empty()) { std::cerr << "cannot resolve working directory\n"; return 2; }
  std::string root_check = root, work_check = work;
#ifdef _WIN32
  root_check = lower(root_check); work_check = lower(work_check);
#endif
  if (work_check == root_check || (work_check.size() > root_check.size() &&
      work_check.compare(0, root_check.size(), root_check) == 0 &&
      (root_check.back() == '/' || work_check[root_check.size()] == '/'))) {
    std::cerr << "work directory must be outside spec root\n"; return 2;
  }
  if (paths.size() == 1 && filter.empty() && !ends(paths[0], ".hrx") &&
      file_exists(root + "/" + paths[0]) == 0) {
    filter = paths[0]; paths.clear();
  }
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
      SassHrxStatus status = sass_hrx_parse(data.data(), data.size(), &archive->hrx, &offset);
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
  if (hrx_fs::create_dir(work) != 0) { std::cerr << "cannot create new work directory " << work << "\n"; return 2; }
  std::vector<hrx_fs::CreatedPath> created;
  created.push_back(hrx_fs::CreatedPath{work, true});
  std::vector<Result> results(cases.size());
  for (size_t i = 0; i < cases.size(); ++i) {
    results[i].name = make_name(cases[i].archive->path, cases[i].dir);
    results[i].kind = Result::FAIL; results[i].detail = "worker did not return a result";
  }
  jobs = static_cast<unsigned int>((std::min)(static_cast<size_t>(jobs), cases.size()));
  const std::string manifest = work + "/manifest";
  int fd = hrx_fs::create_file(manifest);
  if (fd < 0) { std::cerr << "cannot create manifest\n"; hrx_fs::cleanup(created); return 2; }
  created.push_back(hrx_fs::CreatedPath{manifest, false});
  bool setup_ok = hrx_fs::close_fd(fd) == 0;
  FILE* mf = setup_ok ? open_binary(manifest, true) : NULL;
  setup_ok = mf && cases.size() <= 1000000u && write_string(mf, root) && write_number(mf, static_cast<unsigned int>(cases.size()));
  for (size_t i = 0; setup_ok && i < cases.size(); ++i) setup_ok = write_case(mf, cases[i]);
  if (mf && std::fclose(mf) != 0) setup_ok = false;
  for (unsigned int j = 0; setup_ok && j < jobs; ++j) {
    std::ostringstream name; name << work << "/result-" << j;
    int result_fd = hrx_fs::create_file(name.str());
    if (result_fd < 0) { setup_ok = false; break; }
    created.push_back(hrx_fs::CreatedPath{name.str(), false});
    if (hrx_fs::close_fd(result_fd) != 0) setup_ok = false;
  }
  if (!setup_ok) {
    std::cerr << "cannot create worker control files\n";
    if (!hrx_fs::cleanup(created)) std::cerr << "work directory cleanup failed\n";
    return 2;
  }
  std::atomic<size_t> active(0), peak(0), finished(0);
  std::vector<int> statuses(jobs, -1);
  std::vector<std::thread> workers;
  bool launch_error = false;
  try {
    workers.reserve(jobs);
    for (unsigned int j = 0; j < jobs; ++j) workers.push_back(std::thread([&, j]() {
      size_t current = active.fetch_add(1) + 1, previous = peak.load();
      while (current > previous && !peak.compare_exchange_weak(previous, current)) {}
      statuses[j] = spawn_worker(argv[0], work, j, jobs);
      active.fetch_sub(1);
      finished.fetch_add(1);
    }));
  } catch (const std::exception& e) { std::cerr << "cannot launch worker: " << e.what() << "\n"; launch_error = true; }
  const bool terminal =
#ifdef _WIN32
    _isatty(_fileno(stdout)) != 0;
#else
    isatty(fileno(stdout)) != 0;
#endif
  if (!cli.verbose && terminal && !workers.empty()) {
    std::vector<long> offsets(jobs, 0);
    size_t completed = 0, progress_failed = 0, progress_skipped = 0, progress_unsupported = 0;
    size_t last = static_cast<size_t>(-1);
    while (true) {
      for (unsigned int j = 0; j < jobs; ++j) {
        std::ostringstream name; name << work << "/result-" << j;
        FILE* rf = open_binary(name.str(), false);
        if (!rf) continue;
        if (std::fseek(rf, offsets[j], SEEK_SET) == 0) {
          unsigned int index, kind; std::string detail;
          while (read_number(rf, index) && read_number(rf, kind) && read_string(rf, detail)) {
            offsets[j] = std::ftell(rf);
            ++completed;
            if (kind == Result::FAIL) ++progress_failed;
            else if (kind == Result::SKIP) ++progress_skipped;
            else if (kind == Result::UNSUPPORTED) ++progress_unsupported;
          }
        }
        std::fclose(rf);
      }
      if (completed != last) {
        std::cout << "\r" << completed << "/" << cases.size() << " completed fail=" << progress_failed
                  << " skip=" << progress_skipped << " unsupported=" << progress_unsupported << std::flush;
        last = completed;
      }
      if (finished.load() == workers.size()) break;
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    std::cout << "\n";
  }
  for (size_t j = 0; j < workers.size(); ++j) workers[j].join();
  std::vector<bool> received(cases.size(), false);
  for (unsigned int j = 0; j < jobs; ++j) {
    if (statuses[j] != 0) { std::cerr << "worker " << j << " failed with status " << statuses[j] << "\n"; launch_error = true; }
    std::ostringstream name; name << work << "/result-" << j;
    FILE* rf = open_binary(name.str(), false);
    if (!rf) { launch_error = true; continue; }
    unsigned int index, kind;
    while (read_number(rf, index)) {
      std::string detail;
      if (index >= cases.size() || index % jobs != j || received[index] || !read_number(rf, kind) || kind > Result::UNSUPPORTED || !read_string(rf, detail)) {
        std::cerr << "invalid worker result " << j << "\n"; launch_error = true; break;
      }
      received[index] = true; results[index].kind = static_cast<Result::Kind>(kind); results[index].detail = detail;
    }
    if (std::ferror(rf)) launch_error = true;
    std::fclose(rf);
  }
  size_t passed = 0, failed = launch_error ? 1 : 0, skipped = 0, unsupported = 0;
  for (size_t i = 0; i < results.size(); ++i) {
    const Result& r = results[i];
    const char* label = r.kind == Result::PASS ? "PASS" : r.kind == Result::FAIL ? "FAIL" : r.kind == Result::SKIP ? "SKIP" : "UNSUPPORTED";
    if (r.kind == Result::PASS) ++passed; else if (r.kind == Result::FAIL) ++failed; else if (r.kind == Result::SKIP) ++skipped; else ++unsupported;
    if (cli.verbose || r.kind == Result::FAIL || r.kind == Result::UNSUPPORTED)
      std::cout << label << " " << r.name << (r.detail.empty() ? "" : ": " + r.detail) << "\n";
  }
  if (!hrx_fs::cleanup(created)) { std::cerr << "could not remove owned work directory " << work << "\n"; ++failed; }
  for (size_t i = 0; i < archives.size(); ++i) delete archives[i];
  std::cout << "cases=" << cases.size() << " pass=" << passed << " fail=" << failed << " skip=" << skipped << " unsupported=" << unsupported << " peak-workers=" << peak.load() << "\n";
  return failed || unsupported || cases.empty() ? 1 : 0;
}
