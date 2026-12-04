/* SPDX-License-Identifier: MIT */
#ifndef LIBSASS_HRX_FILESYSTEM_HPP
#define LIBSASS_HRX_FILESYSTEM_HPP

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>
#include <fcntl.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#include <io.h>
#else
#include <unistd.h>
#endif

namespace hrx_fs {
#ifdef _WIN32
inline std::wstring wide(const std::string& path)
{
  const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.c_str(), -1, NULL, 0);
  if (!count) return std::wstring();
  std::vector<wchar_t> text(static_cast<size_t>(count));
  if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.c_str(), -1, &text[0], count)) return std::wstring();
  DWORD length = GetFullPathNameW(&text[0], 0, NULL, NULL);
  if (!length) return std::wstring();
  std::vector<wchar_t> full(static_cast<size_t>(length) + 1);
  if (!GetFullPathNameW(&text[0], static_cast<DWORD>(full.size()), &full[0], NULL)) return std::wstring();
  std::wstring result(&full[0]);
  if (result.compare(0, 4, L"\\\\?\\") == 0) return result;
  if (result.compare(0, 2, L"\\\\") == 0) return L"\\\\?\\UNC\\" + result.substr(2);
  return L"\\\\?\\" + result;
}
inline int create_dir(const std::string& path) { std::wstring p = wide(path); return p.empty() ? -1 : _wmkdir(p.c_str()); }
inline bool real_directory(const std::string& path)
{
  std::wstring p = wide(path);
  DWORD a = p.empty() ? INVALID_FILE_ATTRIBUTES : GetFileAttributesW(p.c_str());
  return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) && !(a & FILE_ATTRIBUTE_REPARSE_POINT);
}
inline int create_file(const std::string& path)
{
  std::wstring p = wide(path);
  return p.empty() ? -1 : _wopen(p.c_str(), _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY, _S_IREAD | _S_IWRITE);
}
inline int write_fd(int fd, const char* data, unsigned int size) { return _write(fd, data, size); }
inline int close_fd(int fd) { return _close(fd); }
inline int remove_file(const std::string& path) { std::wstring p = wide(path); return p.empty() ? -1 : _wunlink(p.c_str()); }
inline int remove_dir(const std::string& path) { std::wstring p = wide(path); return p.empty() ? -1 : _wrmdir(p.c_str()); }
#else
inline int create_dir(const std::string& path) { return mkdir(path.c_str(), 0777); }
inline bool real_directory(const std::string& path)
{
  struct stat st;
  return lstat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
inline int create_file(const std::string& path)
{
  return open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0666);
}
inline int write_fd(int fd, const char* data, unsigned int size) { return static_cast<int>(write(fd, data, size)); }
inline int close_fd(int fd) { return close(fd); }
inline int remove_file(const std::string& path) { return unlink(path.c_str()); }
inline int remove_dir(const std::string& path) { return rmdir(path.c_str()); }
#endif

inline bool safe_component(const std::string& name)
{
#ifdef _WIN32
  if (name.empty() || name[name.size() - 1] == '.' || name[name.size() - 1] == ' ' ||
      name.find_first_of("<>\"|?*") != std::string::npos) return false;
  std::string stem = name.substr(0, name.find('.'));
  for (size_t i = 0; i < stem.size(); ++i)
    if (stem[i] >= 'a' && stem[i] <= 'z') stem[i] = static_cast<char>(stem[i] - 'a' + 'A');
  if (stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL" ||
      (stem.size() == 4 && (stem.compare(0, 3, "COM") == 0 || stem.compare(0, 3, "LPT") == 0) && stem[3] >= '1' && stem[3] <= '9')) return false;
#else
  (void)name;
#endif
  return true;
}

struct CreatedPath { std::string path; bool directory; };
inline bool cleanup(const std::vector<CreatedPath>& paths)
{
  bool ok = true;
  // Remove only recorded creations, in reverse order so directories are empty.
  for (size_t i = paths.size(); i > 0; --i) {
    const CreatedPath& path = paths[i - 1];
    if ((path.directory ? remove_dir(path.path) : remove_file(path.path)) != 0) ok = false;
  }
  return ok;
}

/* The new root, all its ancestors, and created directories must be protected
 * from untrusted writers throughout extraction. Never writes existing files.
 * Errors leave the partial tree for inspection. */
inline bool unpack(const struct SassHrx* archive, const std::string& root, std::string& error,
                   std::vector<CreatedPath>* created = NULL)
{
  if (create_dir(root) != 0) { error = "cannot create new output directory: " + root; return false; }
  if (created) created->push_back(CreatedPath{root, true});
  // Only directories created by this extraction may be reused on EEXIST.
  std::set<std::string> directories;
  directories.insert(root);
  for (size_t i = 0; i < sass_hrx_get_count(archive); ++i) {
    const std::string name(sass_hrx_get_path(archive, i));
    std::string path = root;
    size_t pos = 0;
    while (pos < name.size()) {
      size_t slash = name.find('/', pos);
      if (slash == std::string::npos) slash = name.size();
      std::string part = name.substr(pos, slash - pos);
      if (!safe_component(part) || !real_directory(path)) { error = "unsafe extraction path: " + name; return false; }
      path += "/" + part;
      if (slash < name.size() || sass_hrx_get_is_directory(archive, i)) {
        if (create_dir(path) == 0) {
          directories.insert(path);
          if (created) created->push_back(CreatedPath{path, true});
        } else if (errno != EEXIST || !directories.count(path) || !real_directory(path)) {
          error = "cannot create directory or aliased path: " + path; return false;
        }
      } else {
        int fd = create_file(path);
        if (fd < 0) { error = "cannot create new file: " + path; return false; }
        if (created) created->push_back(CreatedPath{path, false});
        size_t length = 0, written = 0;
        const char* bytes = sass_hrx_get_content(archive, i, &length);
        bool ok = true;
        while (written < length) {
          unsigned int chunk = static_cast<unsigned int>((length - written) > 65536 ? 65536 : (length - written));
          int n = write_fd(fd, bytes + written, chunk);
          if (n <= 0) { ok = false; break; }
          written += static_cast<size_t>(n);
        }
        if (close_fd(fd) != 0) ok = false;
        if (!ok) { error = "cannot write file: " + path; return false; }
      }
      pos = slash + 1;
    }
  }
  return true;
}
}
#endif
