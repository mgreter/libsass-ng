/* SPDX-License-Identifier: MIT */
#include <sass/vfs.h>
#include "file.hpp"
#include "unicode.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <list>
#include <map>
#include <new>
#include <string>
#include <vector>
namespace {
struct Entry {
  void* cookie;
  SassVfsLoader loader;
  SassVfsReleaser releaser;
  std::string bytes;
  std::string disk_path;
  size_t pins;
  bool loaded, disk;
  std::list<std::string>::iterator lru;
  Entry() : cookie(NULL), loader(NULL), releaser(NULL), pins(0), loaded(false), disk(false) {}
};
std::string key(const char* path) {
  std::string p(path);
  std::replace(p.begin(), p.end(), '\\', '/');
  size_t start = 0;
  std::string prefix;
  size_t scheme = p.find("://");
  if (scheme != std::string::npos) { prefix = p.substr(0, scheme + 3); start = scheme + 3; }
  else if (p.size() >= 3 && p[1] == ':' && p[2] == '/') { prefix = p.substr(0, 3); start = 3; }
  else if (p.size() >= 2 && p[0] == '/' && p[1] == '/') { prefix = "//"; start = 2; }
  else if (!p.empty() && p[0] == '/') { prefix = "/"; start = 1; }
  std::vector<std::string> components;
  while (start <= p.size()) {
    size_t end = p.find('/', start);
    if (end == std::string::npos) end = p.size();
    std::string component = p.substr(start, end - start);
    if (component == "..") { if (!components.empty()) components.pop_back(); }
    else if (!component.empty() && component != ".") components.push_back(component);
    if (end == p.size()) break;
    start = end + 1;
  }
  std::string result = prefix;
  for (size_t i = 0; i < components.size(); ++i) {
    if (!result.empty() && result.back() != '/') result += '/';
    result += components[i];
  }
#ifdef _WIN32
  for (size_t i = 0; i < result.size(); ++i)
    if (result[i] >= 'A' && result[i] <= 'Z') result[i] += 'a' - 'A';
#endif
  return result;
}
}
struct SassVfs {
  std::map<std::string, Entry> entries;
  std::list<std::string> lru;
  size_t bytes, byte_limit, file_limit;
  std::string base;
  SassVfsDuplicatePolicy policy;
  SassVfsWarning warning;
  void* warning_cookie;
  bool disk_fallback;
  SassVfs(size_t b, size_t f, const std::string& root, SassVfsDuplicatePolicy p, SassVfsWarning w, void* cookie, bool disk)
    : bytes(0), byte_limit(b), file_limit(f), base(root), policy(p), warning(w), warning_cookie(cookie), disk_fallback(disk) {}
};
struct SassVfsView { Entry* entry; };
namespace {
std::string resolve(const SassVfs* vfs, const char* path) {
  return key(Sass::File::is_absolute_path(path) ? path : (vfs->base + "/" + path).c_str());
}
bool disk_exists(const std::string& path, const std::string& base) {
  sass::cachemap::str<sass::string, bool> cache;
  return Sass::File::file_exists(path.c_str(), base.c_str(), cache, NULL);
}
SassVfsStatus disk_load(const std::string& path, std::string& bytes) {
#ifdef _WIN32
  sass::wstring wide = Sass::Unicode::utf8to16(path.c_str());
  FILE* file = _wfopen(wide.c_str(), L"rb");
#else
  FILE* file = std::fopen(path.c_str(), "rb");
#endif
  if (!file) return SASS_VFS_LOAD_FAILED;
  struct CloseFile { FILE* file; ~CloseFile() { std::fclose(file); } } close = { file };
  char chunk[8192]; size_t count;
  while ((count = std::fread(chunk, 1, sizeof(chunk), file)) != 0) bytes.append(chunk, count);
  return std::ferror(file) ? SASS_VFS_LOAD_FAILED : SASS_VFS_OK;
}
void drop(SassVfs* vfs, Entry& entry) {
  vfs->bytes -= entry.bytes.size();
  vfs->lru.erase(entry.lru);
  std::string().swap(entry.bytes);
  entry.loaded = false;
}
struct ProviderBuffer {
  Entry& entry;
  const char* bytes;
  size_t length;
  ProviderBuffer(Entry& e) : entry(e), bytes(NULL), length(0) {}
  ~ProviderBuffer() { if (entry.releaser && bytes) { try { entry.releaser(entry.cookie, bytes, length); } catch (...) {} } }
};
}
extern "C" {
struct SassVfs* ADDCALL sass_vfs_create_with_options(size_t bytes, size_t files,
  const char* base, enum SassVfsDuplicatePolicy policy, SassVfsWarning warning, void* cookie, bool disk) {
  if (policy < SASS_VFS_DUPLICATE_STRICT || policy > SASS_VFS_DUPLICATE_ALLOW ||
      (policy == SASS_VFS_DUPLICATE_WARN && !warning) || (base && !*base)) return NULL;
  try {
    const sass::string cwd = Sass::get_pwd();
    const sass::string root = base ? Sass::File::rel2abs(base, ".", cwd) : cwd;
    return new SassVfs(bytes, files, key(root.c_str()), policy, warning, cookie, disk);
  } catch (...) { return NULL; }
}
struct SassVfs* ADDCALL sass_vfs_create(size_t bytes, size_t files) {
  return sass_vfs_create_with_options(bytes, files, NULL, SASS_VFS_DUPLICATE_STRICT, NULL, NULL, false);
}
const char* ADDCALL sass_vfs_base(const struct SassVfs* vfs) { return vfs ? vfs->base.c_str() : NULL; }
void ADDCALL sass_vfs_delete(struct SassVfs* vfs) { delete vfs; }
enum SassVfsStatus ADDCALL sass_vfs_register(struct SassVfs* vfs, const char* path,
  void* cookie, SassVfsLoader loader, SassVfsReleaser releaser) {
  if (!vfs || !path || !*path || !loader) return SASS_VFS_INVALID_ARGUMENT;
  try {
    const std::string resolved = resolve(vfs, path);
    std::pair<std::map<std::string, Entry>::iterator, bool> result = vfs->entries.emplace(resolved, Entry());
    Entry& e = result.first->second;
    const bool duplicate = !result.second && !e.disk;
    if (!result.second) {
      if (duplicate && vfs->policy == SASS_VFS_DUPLICATE_STRICT) return SASS_VFS_EXISTS;
      if (e.pins) return SASS_VFS_PINNED;
      if (e.loaded) drop(vfs, e);
    }
    e.cookie = cookie; e.loader = loader; e.releaser = releaser; e.disk = false; e.disk_path.clear();
    if (duplicate && vfs->policy == SASS_VFS_DUPLICATE_WARN) {
      try { vfs->warning(vfs->warning_cookie, resolved.c_str()); } catch (...) {}
    }
    return SASS_VFS_OK;
  } catch (const std::bad_alloc&) { return SASS_VFS_OUT_OF_MEMORY; } catch (...) { return SASS_VFS_INTERNAL_ERROR; }
}
enum SassVfsStatus ADDCALL sass_vfs_exists(const struct SassVfs* vfs, const char* path, bool* exists) {
  if (exists) *exists = false;
  if (!vfs || !path || !exists) return SASS_VFS_INVALID_ARGUMENT;
  try {
    const std::string resolved = resolve(vfs, path);
    *exists = vfs->entries.find(resolved) != vfs->entries.end() ||
      (vfs->disk_fallback && disk_exists(resolved, vfs->base));
    return SASS_VFS_OK;
  } catch (const std::bad_alloc&) { return SASS_VFS_OUT_OF_MEMORY; } catch (...) { return SASS_VFS_INTERNAL_ERROR; }
}
enum SassVfsStatus ADDCALL sass_vfs_acquire(struct SassVfs* vfs, const char* path, struct SassVfsView** out) {
  if (out) *out = NULL;
  if (!vfs || !path || !out) return SASS_VFS_INVALID_ARGUMENT;
  try {
    const std::string resolved = resolve(vfs, path);
    std::map<std::string, Entry>::iterator it = vfs->entries.find(resolved);
    if (it == vfs->entries.end()) {
      if (!vfs->disk_fallback || !disk_exists(resolved, vfs->base)) return SASS_VFS_NOT_FOUND;
      Entry disk; disk.disk = true; disk.disk_path = resolved;
      it = vfs->entries.emplace(resolved, disk).first;
    }
    Entry& e = it->second;
    if (!e.loaded) {
      ProviderBuffer content(e);
      std::string disk_bytes;
      SassVfsStatus status;
      if (e.disk) {
        status = disk_load(e.disk_path, disk_bytes);
        content.bytes = disk_bytes.data(); content.length = disk_bytes.size();
      } else status = e.loader(e.cookie, &content.bytes, &content.length);
      if (status != SASS_VFS_OK) return status;
      if (!content.bytes && content.length) return SASS_VFS_LOAD_FAILED;
      if (vfs->byte_limit && content.length > vfs->byte_limit) return SASS_VFS_LIMIT;
      if (content.length > e.bytes.max_size() || content.length > static_cast<size_t>(-1) - vfs->bytes) return SASS_VFS_OUT_OF_MEMORY;
      while ((vfs->byte_limit && content.length > vfs->byte_limit - vfs->bytes) ||
             (vfs->file_limit && vfs->lru.size() >= vfs->file_limit)) {
        std::list<std::string>::iterator victim = vfs->lru.begin();
        while (victim != vfs->lru.end() && vfs->entries.find(*victim)->second.pins) ++victim;
        if (victim == vfs->lru.end()) return SASS_VFS_LIMIT;
        drop(vfs, vfs->entries.find(*victim)->second);
      }
      e.bytes.assign(content.bytes ? content.bytes : "", content.length);
      try { vfs->lru.push_back(it->first); }
      catch (...) { std::string().swap(e.bytes); throw; }
      e.lru = --vfs->lru.end(); e.loaded = true; vfs->bytes += content.length;
    } else vfs->lru.splice(vfs->lru.end(), vfs->lru, e.lru);
    SassVfsView* view = new SassVfsView;
    view->entry = &e; ++e.pins; *out = view;
    return SASS_VFS_OK;
  } catch (const std::bad_alloc&) { return SASS_VFS_OUT_OF_MEMORY; } catch (...) { return SASS_VFS_INTERNAL_ERROR; }
}
const char* ADDCALL sass_vfs_view_data(const struct SassVfsView* view) { return view ? view->entry->bytes.data() : NULL; }
size_t ADDCALL sass_vfs_view_length(const struct SassVfsView* view) { return view ? view->entry->bytes.size() : 0; }
void ADDCALL sass_vfs_release(struct SassVfsView* view) { if (view) { --view->entry->pins; delete view; } }
enum SassVfsStatus ADDCALL sass_vfs_discard(struct SassVfs* vfs, const char* path) {
  if (!vfs || !path) return SASS_VFS_INVALID_ARGUMENT;
  try {
    std::map<std::string, Entry>::iterator it = vfs->entries.find(resolve(vfs, path));
    if (it == vfs->entries.end()) return SASS_VFS_NOT_FOUND;
    if (it->second.pins) return SASS_VFS_PINNED;
    if (it->second.loaded) drop(vfs, it->second);
    return SASS_VFS_OK;
  } catch (const std::bad_alloc&) { return SASS_VFS_OUT_OF_MEMORY; } catch (...) { return SASS_VFS_INTERNAL_ERROR; }
}
size_t ADDCALL sass_vfs_loaded_bytes(const struct SassVfs* vfs) { return vfs ? vfs->bytes : 0; }
size_t ADDCALL sass_vfs_loaded_files(const struct SassVfs* vfs) { return vfs ? vfs->lru.size() : 0; }
const char* ADDCALL sass_vfs_status_message(enum SassVfsStatus status) {
  switch (status) {
    case SASS_VFS_OK: return "success";
    case SASS_VFS_INVALID_ARGUMENT: return "invalid VFS argument";
    case SASS_VFS_NOT_FOUND: return "VFS path not registered";
    case SASS_VFS_EXISTS: return "VFS path already registered";
    case SASS_VFS_LOAD_FAILED: return "VFS provider failed";
    case SASS_VFS_LIMIT: return "VFS cache limit exceeded";
    case SASS_VFS_PINNED: return "VFS content is pinned";
    case SASS_VFS_OUT_OF_MEMORY: return "VFS out of memory";
    default: return "VFS internal error";
  }
}
}
