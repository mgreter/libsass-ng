/* SPDX-License-Identifier: MIT */
#include <sass/vfs.h>
#include "file.hpp"
#include <algorithm>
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
  size_t pins;
  bool loaded;
  std::list<std::string>::iterator lru;
  Entry() : cookie(NULL), loader(NULL), releaser(NULL), pins(0), loaded(false) {}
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
  SassVfs(size_t b, size_t f) : bytes(0), byte_limit(b), file_limit(f) {}
};
struct SassVfsView { Entry* entry; };
namespace {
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
struct SassVfs* ADDCALL sass_vfs_create(size_t bytes, size_t files) {
  try { return new SassVfs(bytes, files); } catch (...) { return NULL; }
}
void ADDCALL sass_vfs_delete(struct SassVfs* vfs) { delete vfs; }
enum SassVfsStatus ADDCALL sass_vfs_register(struct SassVfs* vfs, const char* path,
  void* cookie, SassVfsLoader loader, SassVfsReleaser releaser) {
  if (!vfs || !path || !*path || !loader || !Sass::File::is_absolute_path(path)) return SASS_VFS_INVALID_ARGUMENT;
  try {
    std::pair<std::map<std::string, Entry>::iterator, bool> result = vfs->entries.emplace(key(path), Entry());
    if (!result.second) return SASS_VFS_EXISTS;
    Entry& e = result.first->second; e.cookie = cookie; e.loader = loader; e.releaser = releaser;
    return SASS_VFS_OK;
  } catch (const std::bad_alloc&) { return SASS_VFS_OUT_OF_MEMORY; } catch (...) { return SASS_VFS_INTERNAL_ERROR; }
}
enum SassVfsStatus ADDCALL sass_vfs_exists(const struct SassVfs* vfs, const char* path, bool* exists) {
  if (exists) *exists = false;
  if (!vfs || !path || !exists) return SASS_VFS_INVALID_ARGUMENT;
  try { *exists = vfs->entries.find(key(path)) != vfs->entries.end(); return SASS_VFS_OK; }
  catch (const std::bad_alloc&) { return SASS_VFS_OUT_OF_MEMORY; } catch (...) { return SASS_VFS_INTERNAL_ERROR; }
}
enum SassVfsStatus ADDCALL sass_vfs_acquire(struct SassVfs* vfs, const char* path, struct SassVfsView** out) {
  if (out) *out = NULL;
  if (!vfs || !path || !out) return SASS_VFS_INVALID_ARGUMENT;
  try {
    std::map<std::string, Entry>::iterator it = vfs->entries.find(key(path));
    if (it == vfs->entries.end()) return SASS_VFS_NOT_FOUND;
    Entry& e = it->second;
    if (!e.loaded) {
      ProviderBuffer content(e);
      SassVfsStatus status = e.loader(e.cookie, &content.bytes, &content.length);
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
    std::map<std::string, Entry>::iterator it = vfs->entries.find(key(path));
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
