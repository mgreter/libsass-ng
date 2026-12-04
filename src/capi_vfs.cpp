/* SPDX-License-Identifier: MIT */
#include <sass/vfs.h>
#include <sass/hrx.h>
#include "file.hpp"
#include "unicode.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <list>
#include <map>
#include <memory>
#include <new>
#include <string>
#include <vector>
namespace {
void release_buffer(char* bytes, size_t length, SassVfsBufferRelease release, void* cookie) {
  if (!bytes) return;
  try { if (release) release(cookie, bytes, length); else sass_free_memory(bytes); } catch (...) {}
}
/* A borrowed buffer is never released by the VFS. */
void ADDCALL retain_borrowed(void*, char*, size_t) {}
struct Backing {
  void* cookie;
  SassVfsLoader loader;
  SassVfsContentLoader content_loader;
  SassVfsHrxLoader hrx_loader;
  SassVfsDestroyCookie destroy;
  SassVfsBufferRelease release;
  void* release_cookie;
  SassHrx* archive;
  std::vector<std::pair<std::string, bool> > manifest;
  char* bytes;
  std::string disk_path;
  size_t pins, refs, size;
  bool loaded, disk, fallback, hrx, owned;
  std::list<Backing*>::iterator lru;
  Backing() : cookie(NULL), loader(NULL), content_loader(NULL), hrx_loader(NULL), destroy(NULL), release(NULL),
    release_cookie(NULL), archive(NULL), bytes(NULL), pins(0), refs(0), size(0), loaded(false), disk(false), fallback(false), hrx(false), owned(false) {}
  ~Backing() {
    if (hrx) sass_hrx_delete(archive);
    else release_buffer(bytes, size, release, release_cookie);
    if (owned && destroy) { try { destroy(cookie); } catch (...) {} }
  }
  /* Without a source to reload from, resident content cannot be reclaimed. */
  bool reloadable() const { return hrx ? (hrx_loader != NULL || !disk_path.empty()) : (loader != NULL || content_loader != NULL || disk); }
};
struct Entry {
  std::shared_ptr<Backing> backing;
  size_t index;
  Entry() : index(0) {}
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
  std::list<Backing*> lru;
  std::vector<std::shared_ptr<Backing> > empty_archives;
  size_t bytes, byte_limit, file_limit;
  std::string base;
  SassVfsDuplicatePolicy policy;
  SassVfsWarning warning;
  void* warning_cookie;
  bool disk_fallback, parent_frozen, virtual_only;
  SassVfs* parent;
  SassVfs(size_t b, size_t f, const std::string& root, SassVfsDuplicatePolicy p, SassVfsWarning w, void* cookie, bool disk)
    : bytes(0), byte_limit(b), file_limit(f), base(root), policy(p), warning(w), warning_cookie(cookie), disk_fallback(disk), parent_frozen(false), virtual_only(false), parent(NULL) {}
};
struct SassVfsView { std::shared_ptr<Backing> backing; const char* data; size_t length; };
namespace Sass {
/* Compiler lookup caches depend on every ancestor link remaining unchanged. */
void freeze_vfs_parents(SassVfs* vfs) {
  for (; vfs; vfs = vfs->parent) vfs->parent_frozen = true;
}
/* A private request proxy carries the compiler policy through parent lookup. */
SassVfs* create_virtual_only_vfs(SassVfs* parent, const char* base) {
  std::unique_ptr<SassVfs> proxy(new SassVfs(64u * 1024u * 1024u, 1024,
    key(base), SASS_VFS_DUPLICATE_STRICT, NULL, NULL, false));
  proxy->parent = parent;
  proxy->virtual_only = true;
  freeze_vfs_parents(proxy.get());
  return proxy.release();
}
}
namespace {
/* The caller resolves against the requesting base once. Cached disk fallback
 * entries must not hide explicit registrations in ancestors. */
template <class Vfs>
Vfs* explicit_owner(Vfs* vfs, const std::string& path) {
  for (; vfs; vfs = vfs->parent) {
    const auto it = vfs->entries.find(path);
    if (it != vfs->entries.end() && !it->second.backing->fallback) return vfs;
  }
  return NULL;
}

std::string append_path(const std::string& base, const char* path) {
  return base + (!base.empty() && base[base.size() - 1] == '/' ? "" : "/") + path;
}
std::string resolve(const SassVfs* vfs, const char* path) {
  return key(Sass::File::is_absolute_path(path) ? path : append_path(vfs->base, path).c_str());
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
void drop(SassVfs* vfs, Backing& backing) {
  vfs->bytes -= backing.size;
  vfs->lru.erase(backing.lru);
  if (backing.hrx) { sass_hrx_delete(backing.archive); backing.archive = NULL; }
  else {
    release_buffer(backing.bytes, backing.size, backing.release, backing.release_cookie);
    backing.bytes = NULL; backing.release = NULL; backing.release_cookie = NULL;
  }
  backing.loaded = false;
  backing.size = 0;
}
SassVfsStatus room(SassVfs* vfs, size_t size, Backing* replaced = NULL) {
  size_t bytes = vfs->bytes, files = vfs->lru.size();
  /* Preflight all victims before eviction so a limit failure leaves the cache
   * unchanged. A replaced archive remains resident if other entries share it. */
  std::vector<Backing*> victims;
  if (replaced && replaced->loaded && replaced->refs == 1) { bytes -= replaced->size; --files; }
  if ((vfs->byte_limit && size > vfs->byte_limit) || size > static_cast<size_t>(-1) - bytes)
    return size > static_cast<size_t>(-1) - bytes ? SASS_VFS_OUT_OF_MEMORY : SASS_VFS_LIMIT;
  while ((vfs->byte_limit && (bytes > vfs->byte_limit || size > vfs->byte_limit - bytes)) ||
         (vfs->file_limit && files >= vfs->file_limit)) {
    std::list<Backing*>::const_iterator i = vfs->lru.begin();
    while (i != vfs->lru.end() &&
      ((*i == replaced && replaced->loaded && replaced->refs == 1) || (*i)->pins || !(*i)->reloadable() ||
       std::find(victims.begin(), victims.end(), *i) != victims.end())) ++i;
    if (i == vfs->lru.end()) return SASS_VFS_LIMIT;
    Backing* victim = *i;
    victims.push_back(victim);
    bytes -= victim->size; --files;
  }
  for (size_t i = 0; i < victims.size(); ++i) drop(vfs, *victims[i]);
  return SASS_VFS_OK;
}
void unlink_entry(SassVfs* vfs, const std::shared_ptr<Backing>& backing) {
  if (--backing->refs == 0 && backing->loaded) drop(vfs, *backing);
}
struct ProviderBuffer {
  SassVfsBuffer buffer;
  ProviderBuffer() { buffer.bytes = NULL; buffer.length = 0; buffer.release = NULL; buffer.release_cookie = NULL; }
  ~ProviderBuffer() { release_buffer(buffer.bytes, buffer.length, buffer.release, buffer.release_cookie); }
};
bool archive_size(const SassHrx* archive, size_t& total) {
  total = 0;
  for (size_t i = 0; i < sass_hrx_get_count(archive); ++i) {
    size_t n = 0; sass_hrx_get_content(archive, i, &n);
    if (n > static_cast<size_t>(-1) - total) return false;
    total += n;
  }
  return true;
}
bool matching_manifest(const Backing& backing, const SassHrx* archive) {
  if (sass_hrx_get_count(archive) != backing.manifest.size()) return false;
  for (size_t i = 0; i < backing.manifest.size(); ++i)
    if (backing.manifest[i].first != sass_hrx_get_path(archive, i) ||
        backing.manifest[i].second != sass_hrx_get_is_directory(archive, i)) return false;
  return true;
}
SassVfsStatus register_owned(SassVfs* vfs, const char* path, char* bytes, size_t length,
  SassVfsBufferRelease release, void* release_cookie, void* loader_cookie, SassVfsLoader loader) {
  if (!vfs || !path || !*path || (!bytes && length)) return SASS_VFS_INVALID_ARGUMENT;
  const std::string resolved = resolve(vfs, path);
  std::map<std::string, Entry>::iterator entry = vfs->entries.find(resolved);
  const bool present = entry != vfs->entries.end();
  const bool duplicate = present && !entry->second.backing->fallback;
  if (duplicate && vfs->policy == SASS_VFS_DUPLICATE_STRICT) return SASS_VFS_EXISTS;
  if (present && entry->second.backing->pins) return SASS_VFS_PINNED;
  std::shared_ptr<Backing> old = present ? entry->second.backing : std::shared_ptr<Backing>();
  std::shared_ptr<Backing> backing(new Backing);
  backing->cookie = loader_cookie; backing->loader = loader; backing->refs = 1;
  std::list<Backing*> pending; pending.push_back(backing.get());
  bool inserted = false;
  if (!present) {
    try { entry = vfs->entries.emplace(resolved, Entry()).first; inserted = true; }
    catch (...) { throw; }
  }
  SassVfsStatus status;
  try { status = room(vfs, length, old.get()); }
  catch (...) { if (inserted) vfs->entries.erase(entry); throw; }
  if (status != SASS_VFS_OK) { if (inserted) vfs->entries.erase(entry); return status; }
  if (present) unlink_entry(vfs, old);
  /* Only now does the backing take responsibility for releasing the bytes. */
  backing->bytes = bytes; backing->release = release; backing->release_cookie = release_cookie;
  backing->size = length; backing->loaded = true;
  entry->second.backing = backing; entry->second.index = 0;
  vfs->lru.splice(vfs->lru.end(), pending); backing->lru = --vfs->lru.end();
  vfs->bytes += length;
  if (duplicate && vfs->policy == SASS_VFS_DUPLICATE_WARN) {
    try { vfs->warning(vfs->warning_cookie, resolved.c_str()); } catch (...) {}
  }
  return SASS_VFS_OK;
}

}
extern "C" {
/* Create a VFS with bounded defaults. */
struct SassVfs* ADDCALL sass_vfs_create(void) {
  try {
    const sass::string cwd = Sass::get_pwd();
    return new SassVfs(64u * 1024u * 1024u, 1024, key(cwd.c_str()), SASS_VFS_DUPLICATE_STRICT, NULL, NULL, false);
  } catch (...) { return NULL; }
}
/* Parent links are non-owning and fixed before namespace use or attachment. */
enum SassVfsStatus ADDCALL sass_vfs_set_parent(struct SassVfs* vfs, struct SassVfs* parent) {
  if (!vfs) return SASS_VFS_INVALID_ARGUMENT;
  for (const SassVfs* ancestor = parent; ancestor; ancestor = ancestor->parent)
    if (ancestor == vfs) return SASS_VFS_INVALID_ARGUMENT;
  if (vfs->parent_frozen || !vfs->entries.empty() || !vfs->empty_archives.empty()) return SASS_VFS_EXISTS;
  vfs->parent = parent; return SASS_VFS_OK;
}
struct SassVfs* ADDCALL sass_vfs_get_parent(const struct SassVfs* vfs) { return vfs ? vfs->parent : NULL; }
/* Set the base before registering paths. */
enum SassVfsStatus ADDCALL sass_vfs_set_base(struct SassVfs* vfs, const char* base) {
  if (!vfs || (base && !*base)) return SASS_VFS_INVALID_ARGUMENT;
  if (!vfs->entries.empty() || !vfs->empty_archives.empty()) return SASS_VFS_EXISTS;
  try {
    const sass::string cwd = Sass::get_pwd();
    const sass::string root = base ? Sass::File::rel2abs(base, ".", cwd) : cwd;
    vfs->base = key(root.c_str()); return SASS_VFS_OK;
  } catch (const std::bad_alloc&) { return SASS_VFS_OUT_OF_MEMORY; } catch (...) { return SASS_VFS_INTERNAL_ERROR; }
}
/* Reconfigure cache limits without modifying anything if pins prevent it. */
static SassVfsStatus set_limits(SassVfs* vfs, size_t bytes, size_t files) {
  if (!vfs) return SASS_VFS_INVALID_ARGUMENT;
  size_t resident_bytes = vfs->bytes, resident_files = vfs->lru.size();
  bool blocked_by_pin = false;
  std::vector<Backing*> victims;
  while ((bytes && resident_bytes > bytes) || (files && resident_files > files)) {
    std::list<Backing*>::const_iterator i = vfs->lru.begin();
    while (i != vfs->lru.end() && ((*i)->pins || !(*i)->reloadable() ||
      std::find(victims.begin(), victims.end(), *i) != victims.end())) {
      if ((*i)->pins) blocked_by_pin = true;
      ++i;
    }
    if (i == vfs->lru.end()) return blocked_by_pin ? SASS_VFS_PINNED : SASS_VFS_LIMIT;
    victims.push_back(*i);
    resident_bytes -= (*i)->size; --resident_files;
  }
  for (size_t i = 0; i < victims.size(); ++i) drop(vfs, *victims[i]);
  vfs->byte_limit = bytes; vfs->file_limit = files; return SASS_VFS_OK;
}
/* Set the payload limit, evicting unpinned reloadable backings if necessary. */
enum SassVfsStatus ADDCALL sass_vfs_set_byte_limit(struct SassVfs* vfs, size_t n) {
  try { return set_limits(vfs, n, vfs ? vfs->file_limit : 0); }
  catch (const std::bad_alloc&) { return SASS_VFS_OUT_OF_MEMORY; } catch (...) { return SASS_VFS_INTERNAL_ERROR; }
}
/* Return the configured payload limit. */
size_t ADDCALL sass_vfs_get_byte_limit(const struct SassVfs* vfs) { return vfs ? vfs->byte_limit : 0; }
/* Set the backing limit, evicting unpinned reloadable backings if necessary. */
enum SassVfsStatus ADDCALL sass_vfs_set_file_limit(struct SassVfs* vfs, size_t n) {
  try { return set_limits(vfs, vfs ? vfs->byte_limit : 0, n); }
  catch (const std::bad_alloc&) { return SASS_VFS_OUT_OF_MEMORY; } catch (...) { return SASS_VFS_INTERNAL_ERROR; }
}
/* Return the configured backing limit. */
size_t ADDCALL sass_vfs_get_file_limit(const struct SassVfs* vfs) { return vfs ? vfs->file_limit : 0; }
/* Select registration collision handling. */
enum SassVfsStatus ADDCALL sass_vfs_set_duplicate_policy(struct SassVfs* vfs, enum SassVfsDuplicatePolicy policy) {
  if (!vfs || policy < SASS_VFS_DUPLICATE_STRICT || policy > SASS_VFS_DUPLICATE_ALLOW || (policy == SASS_VFS_DUPLICATE_WARN && !vfs->warning)) return SASS_VFS_INVALID_ARGUMENT;
  vfs->policy = policy; return SASS_VFS_OK;
}
/* Return the registration collision policy. */
enum SassVfsDuplicatePolicy ADDCALL sass_vfs_get_duplicate_policy(const struct SassVfs* vfs) { return vfs ? vfs->policy : SASS_VFS_DUPLICATE_STRICT; }
/* Set the borrowed warning callback and cookie. */
enum SassVfsStatus ADDCALL sass_vfs_set_warning(struct SassVfs* vfs, SassVfsWarning warning, void* cookie) {
  if (!vfs || (!warning && vfs->policy == SASS_VFS_DUPLICATE_WARN)) return SASS_VFS_INVALID_ARGUMENT;
  vfs->warning = warning; vfs->warning_cookie = cookie; return SASS_VFS_OK;
}
/* Return the warning callback. */
SassVfsWarning ADDCALL sass_vfs_get_warning(const struct SassVfs* vfs) { return vfs ? vfs->warning : NULL; }
/* Return the borrowed warning cookie. */
void* ADDCALL sass_vfs_get_warning_cookie(const struct SassVfs* vfs) { return vfs ? vfs->warning_cookie : NULL; }
/* Enable or disable lookup of unregistered disk paths. */
enum SassVfsStatus ADDCALL sass_vfs_set_disk_fallback(struct SassVfs* vfs, bool enabled) {
  if (!vfs) return SASS_VFS_INVALID_ARGUMENT;
  if (!enabled) {
    for (std::map<std::string, Entry>::const_iterator i = vfs->entries.begin(); i != vfs->entries.end(); ++i)
      if (i->second.backing->fallback && i->second.backing->pins) return SASS_VFS_PINNED;
    for (std::map<std::string, Entry>::iterator i = vfs->entries.begin(); i != vfs->entries.end();) {
      if (i->second.backing->fallback) { unlink_entry(vfs, i->second.backing); vfs->entries.erase(i++); }
      else ++i;
    }
  }
  vfs->disk_fallback = enabled; return SASS_VFS_OK;
}
/* Return whether disk fallback is enabled. */
bool ADDCALL sass_vfs_get_disk_fallback(const struct SassVfs* vfs) { return vfs && vfs->disk_fallback; }
/* Return the borrowed registration base. */
const char* ADDCALL sass_vfs_get_base(const struct SassVfs* vfs) { return vfs ? vfs->base.c_str() : NULL; }
/* Release the owned object. */
void ADDCALL sass_vfs_delete(struct SassVfs* vfs) { delete vfs; }
extern "C++" {
/* Register a lazily loaded path. */
static enum SassVfsStatus register_loader(struct SassVfs* vfs, const char* path,
  void* cookie, SassVfsLoader loader, SassVfsContentLoader content_loader) {
  if (!vfs || !path || !*path) return SASS_VFS_INVALID_ARGUMENT;
  try {
    const std::string resolved = resolve(vfs, path);
    std::shared_ptr<Backing> backing(new Backing);
    backing->cookie = cookie; backing->loader = loader; backing->content_loader = content_loader; backing->refs = 1;
    if (!loader && !content_loader) { backing->disk = true; backing->disk_path = resolved; }
    std::map<std::string, Entry>::iterator entry = vfs->entries.find(resolved);
    bool duplicate = entry != vfs->entries.end() && !entry->second.backing->fallback;
    if (duplicate && vfs->policy == SASS_VFS_DUPLICATE_STRICT) return SASS_VFS_EXISTS;
    if (entry != vfs->entries.end() && entry->second.backing->pins) return SASS_VFS_PINNED;
    bool inserted = false;
    if (entry == vfs->entries.end()) {
      entry = vfs->entries.emplace(resolved, Entry()).first; inserted = true;
    }
    if (!inserted) unlink_entry(vfs, entry->second.backing);
    entry->second.backing = backing; entry->second.index = 0;
    if (duplicate && vfs->policy == SASS_VFS_DUPLICATE_WARN) {
      try { vfs->warning(vfs->warning_cookie, resolved.c_str()); } catch (...) {}
    }
    return SASS_VFS_OK;
  } catch (const std::bad_alloc&) { return SASS_VFS_OUT_OF_MEMORY; } catch (...) { return SASS_VFS_INTERNAL_ERROR; }
}
}
/* Register a lazily loaded path using the legacy owned loader contract. */
enum SassVfsStatus ADDCALL sass_vfs_register(struct SassVfs* vfs, const char* path,
  void* cookie, SassVfsLoader loader) { return register_loader(vfs, path, cookie, loader, NULL); }
/* Register a loader with explicit ownership on each result. */
enum SassVfsStatus ADDCALL sass_vfs_register_content_loader(struct SassVfs* vfs, const char* path,
  void* cookie, SassVfsContentLoader loader) {
  if (!loader) return SASS_VFS_INVALID_ARGUMENT;
  return register_loader(vfs, path, cookie, NULL, loader);
}
/* Register a file copy; without a loader its backing is never evicted. */
enum SassVfsStatus ADDCALL sass_vfs_file_copy(struct SassVfs* vfs, const char* path,
  const void* bytes, size_t length, void* loader_cookie, SassVfsLoader loader) {
  if (!vfs || !path || !*path || (!bytes && length)) return SASS_VFS_INVALID_ARGUMENT;
  char* copy = static_cast<char*>(sass_alloc_memory(length ? length : 1));
  if (!copy) return SASS_VFS_OUT_OF_MEMORY;
  if (length) std::memcpy(copy, bytes, length);
  SassVfsStatus status;
  try { status = register_owned(vfs, path, copy, length, NULL, NULL, loader_cookie, loader); }
  catch (const std::bad_alloc&) { sass_free_memory(copy); return SASS_VFS_OUT_OF_MEMORY; }
  catch (...) { sass_free_memory(copy); return SASS_VFS_INTERNAL_ERROR; }
  if (status != SASS_VFS_OK) sass_free_memory(copy);
  return status;
}
/* Take file data only on success; without a loader it is never evicted. */
enum SassVfsStatus ADDCALL sass_vfs_file_take(struct SassVfs* vfs, const char* path,
  struct SassVfsBuffer buffer, void* loader_cookie, SassVfsLoader loader) {
  if (!vfs || !path || !*path || (!buffer.bytes && buffer.length)) return SASS_VFS_INVALID_ARGUMENT;
  char* bytes = buffer.bytes;
  if (!bytes) {
    bytes = static_cast<char*>(sass_alloc_memory(1));
    if (!bytes) return SASS_VFS_OUT_OF_MEMORY;
    buffer.release = NULL; buffer.release_cookie = NULL;
  }
  SassVfsStatus status;
  try { status = register_owned(vfs, path, bytes, buffer.length, buffer.release, buffer.release_cookie, loader_cookie, loader); }
  catch (const std::bad_alloc&) { if (!buffer.bytes) sass_free_memory(bytes); return SASS_VFS_OUT_OF_MEMORY; }
  catch (...) { if (!buffer.bytes) sass_free_memory(bytes); return SASS_VFS_INTERNAL_ERROR; }
  if (status != SASS_VFS_OK && !buffer.bytes) sass_free_memory(bytes);
  return status;
}
/* Register borrowed file data without transferring ownership. */
enum SassVfsStatus ADDCALL sass_vfs_file_borrow(struct SassVfs* vfs, const char* path,
  const void* bytes, size_t length, void* loader_cookie, SassVfsLoader loader) {
  if (!vfs || !path || !*path || (!bytes && length)) return SASS_VFS_INVALID_ARGUMENT;
  static const char empty = 0;
  char* data = const_cast<char*>(bytes ? static_cast<const char*>(bytes) : &empty);
  try { return register_owned(vfs, path, data, length, retain_borrowed, NULL, loader_cookie, loader); }
  catch (const std::bad_alloc&) { return SASS_VFS_OUT_OF_MEMORY; }
  catch (...) { return SASS_VFS_INTERNAL_ERROR; }
}
/* Mount an owned archive under a virtual path. */
enum SassVfsStatus ADDCALL sass_vfs_mount_hrx(struct SassVfs* vfs, const char* path,
  const char* source_path, struct SassHrx* archive, void* cookie, SassVfsHrxLoader loader, SassVfsDestroyCookie destroy) {
  if (!vfs || !path || !*path || !archive || (!loader && (!source_path || !*source_path))) return SASS_VFS_INVALID_ARGUMENT;
  try {
    typedef std::map<std::string, Entry> Entries;
    struct Member { std::string path; size_t index; Entries::iterator entry; bool duplicate; };
    const std::string root = resolve(vfs, path);
    std::shared_ptr<Backing> backing(new Backing);
    backing->hrx = true; backing->hrx_loader = loader; backing->cookie = cookie; backing->destroy = destroy;
    if (!loader) backing->disk_path = resolve(vfs, source_path);
    std::vector<Member> members;
    std::map<std::string, bool> seen;
    const size_t count = sass_hrx_get_count(archive);
    backing->manifest.reserve(count); members.reserve(count);
    size_t size;
    if (!archive_size(archive, size)) return SASS_VFS_OUT_OF_MEMORY;
    for (size_t i = 0; i < count; ++i) {
      const char* name = sass_hrx_get_path(archive, i);
      const bool directory = sass_hrx_get_is_directory(archive, i);
      backing->manifest.push_back(std::make_pair(std::string(name), directory));
      if (directory) continue;
      Member member; member.path = key(append_path(root, name).c_str()); member.index = i;
      if (!seen.emplace(member.path, true).second) return SASS_VFS_EXISTS;
      member.entry = vfs->entries.find(member.path);
      member.duplicate = member.entry != vfs->entries.end() && !member.entry->second.backing->fallback;
      if (member.duplicate && vfs->policy == SASS_VFS_DUPLICATE_STRICT) return SASS_VFS_EXISTS;
      if (member.entry != vfs->entries.end() && member.entry->second.backing->pins) return SASS_VFS_PINNED;
      members.push_back(member);
    }
    std::list<Backing*> pending;
    if (!members.empty()) pending.push_back(backing.get());
    std::vector<Entries::iterator> inserted;
    inserted.reserve(members.size());
    if (members.empty()) vfs->empty_archives.push_back(backing);
    struct Rollback {
      Entries& entries; std::vector<Entries::iterator>& inserted; bool commit;
      Rollback(Entries& entry_map, std::vector<Entries::iterator>& added_entries)
        : entries(entry_map), inserted(added_entries), commit(false) {}
      Rollback(const Rollback&) = delete;
      Rollback& operator=(const Rollback&) = delete;
      ~Rollback() { if (!commit) for (size_t i = 0; i < inserted.size(); ++i) entries.erase(inserted[i]); }
    } rollback(vfs->entries, inserted);
    for (size_t i = 0; i < members.size(); ++i) {
      if (members[i].entry == vfs->entries.end()) {
        members[i].entry = vfs->entries.emplace(members[i].path, Entry()).first;
        inserted.push_back(members[i].entry);
      }
    }
    for (size_t i = 0; i < members.size(); ++i) {
      Entry& entry = members[i].entry->second;
      if (entry.backing) unlink_entry(vfs, entry.backing);
      entry.backing = backing; entry.index = members[i].index;
    }
    backing->refs = members.size(); backing->owned = true; backing->archive = archive;
    rollback.commit = true;
    if (!members.empty() && room(vfs, size) == SASS_VFS_OK) {
      backing->loaded = true; backing->size = size;
      vfs->lru.splice(vfs->lru.end(), pending); backing->lru = --vfs->lru.end();
      vfs->bytes += size;
    } else { sass_hrx_delete(backing->archive); backing->archive = NULL; }
    if (vfs->policy == SASS_VFS_DUPLICATE_WARN) {
      for (size_t i = 0; i < members.size(); ++i) if (members[i].duplicate)
        try { vfs->warning(vfs->warning_cookie, members[i].path.c_str()); } catch (...) {}
    }
    return SASS_VFS_OK;
  } catch (const std::bad_alloc&) { return SASS_VFS_OUT_OF_MEMORY; } catch (...) { return SASS_VFS_INTERNAL_ERROR; }
}
/* Check whether a path is registered or available via fallback. */
enum SassVfsStatus ADDCALL sass_vfs_exists(const struct SassVfs* vfs, const char* path, bool* exists) {
  if (exists) *exists = false;
  if (!vfs || !path || !exists) return SASS_VFS_INVALID_ARGUMENT;
  try {
    const std::string resolved = resolve(vfs, path);
    const SassVfs* owner = explicit_owner(vfs, resolved);
    if (vfs->virtual_only) {
      if (owner) {
        const Backing& backing = *owner->entries.find(resolved)->second.backing;
        *exists = !backing.disk && !(backing.hrx && !backing.hrx_loader);
      }
    } else {
      *exists = owner != NULL ||
        (vfs->disk_fallback && (vfs->entries.find(resolved) != vfs->entries.end() || disk_exists(resolved, vfs->base)));
    }
    return SASS_VFS_OK;
  } catch (const std::bad_alloc&) { return SASS_VFS_OUT_OF_MEMORY; } catch (...) { return SASS_VFS_INTERNAL_ERROR; }
}
/* Acquire a pinned view of a registered file. */
enum SassVfsStatus ADDCALL sass_vfs_acquire(struct SassVfs* vfs, const char* path, struct SassVfsView** out) {
  if (out) *out = NULL;
  if (!vfs || !path || !out) return SASS_VFS_INVALID_ARGUMENT;
  try {
    const std::string resolved = resolve(vfs, path);
    const bool virtual_only = vfs->virtual_only;
    /* Keep the local iterator for the common no-parent path and for fallback;
     * an explicit ancestor wins over fallback without re-resolving its base. */
    std::map<std::string, Entry>::iterator it = vfs->entries.find(resolved);
    if (vfs->parent && (it == vfs->entries.end() || it->second.backing->fallback)) {
      for (SassVfs* ancestor = vfs->parent; ancestor; ancestor = ancestor->parent) {
        std::map<std::string, Entry>::iterator found = ancestor->entries.find(resolved);
        if (found != ancestor->entries.end() && !found->second.backing->fallback) {
          vfs = ancestor; it = found; break;
        }
      }
    }
    if (it == vfs->entries.end()) {
      if (virtual_only) return SASS_VFS_NOT_FOUND;
      if (!vfs->disk_fallback || !disk_exists(resolved, vfs->base)) return SASS_VFS_NOT_FOUND;
      Entry disk; disk.backing.reset(new Backing); disk.backing->disk = true; disk.backing->fallback = true;
      disk.backing->disk_path = resolved; disk.backing->refs = 1;
      it = vfs->entries.emplace(resolved, disk).first;
    }
    /* vfs and it now identify the same owner: loading, LRU accounting and
     * view pins all apply to that backing, not to the requesting child. */
    std::shared_ptr<Backing> backing = it->second.backing;
    if (virtual_only && (backing->disk || (backing->hrx && !backing->hrx_loader))) return SASS_VFS_DENIED;
    if (!backing->loaded) {
      ProviderBuffer content;
      std::string disk_bytes;
      size_t loaded_size = 0;
      SassHrx* loaded_archive = NULL;
      struct ArchiveGuard {
        SassHrx*& archive;
        explicit ArchiveGuard(SassHrx*& loaded) : archive(loaded) {}
        ArchiveGuard(const ArchiveGuard&) = delete;
        ArchiveGuard& operator=(const ArchiveGuard&) = delete;
        ~ArchiveGuard() { sass_hrx_delete(archive); }
      } guard(loaded_archive);
      SassVfsStatus status;
      if (backing->hrx) {
        if (backing->hrx_loader) status = backing->hrx_loader(backing->cookie, &loaded_archive);
        else {
          status = disk_load(backing->disk_path, disk_bytes);
          if (status == SASS_VFS_OK) {
            SassHrxStatus parsed = sass_hrx_parse_copy(disk_bytes.data(), disk_bytes.size(), &loaded_archive, NULL);
            status = parsed == SASS_HRX_OK ? SASS_VFS_OK : parsed == SASS_HRX_OUT_OF_MEMORY ? SASS_VFS_OUT_OF_MEMORY : SASS_VFS_LOAD_FAILED;
          }
        }
        if (status != SASS_VFS_OK) return status;
        if (!loaded_archive || !matching_manifest(*backing, loaded_archive) || !archive_size(loaded_archive, loaded_size)) return SASS_VFS_LOAD_FAILED;
      } else if (backing->disk) {
        status = disk_load(backing->disk_path, disk_bytes);
        content.buffer.length = disk_bytes.size(); loaded_size = content.buffer.length;
        if (status == SASS_VFS_OK) {
          content.buffer.bytes = static_cast<char*>(sass_alloc_memory(content.buffer.length ? content.buffer.length : 1));
          if (!content.buffer.bytes) return SASS_VFS_OUT_OF_MEMORY;
          if (content.buffer.length) std::memcpy(content.buffer.bytes, disk_bytes.data(), content.buffer.length);
        }
      } else if (backing->content_loader) {
        SassVfsContent output = { NULL, 0, SASS_VFS_BUFFER_OWNED, NULL, NULL };
        try { status = backing->content_loader(backing->cookie, &output); }
        catch (...) {
          if (output.ownership == SASS_VFS_BUFFER_OWNED) {
            content.buffer.bytes = const_cast<char*>(output.bytes);
            content.buffer.length = output.length;
            content.buffer.release = output.release;
            content.buffer.release_cookie = output.release_cookie;
          }
          throw;
        }
        if (output.ownership != SASS_VFS_BUFFER_OWNED && output.ownership != SASS_VFS_BUFFER_BORROWED)
          return SASS_VFS_INVALID_ARGUMENT;
        content.buffer.bytes = const_cast<char*>(output.bytes);
        content.buffer.length = output.length;
        content.buffer.release = output.ownership == SASS_VFS_BUFFER_BORROWED ? retain_borrowed : output.release;
        content.buffer.release_cookie = output.release_cookie;
      } else status = backing->loader(backing->cookie, &content.buffer);
      if (status != SASS_VFS_OK) return status;
      if (!backing->hrx && !content.buffer.bytes && content.buffer.length) return SASS_VFS_LOAD_FAILED;
      if (!backing->hrx) loaded_size = content.buffer.length;
      std::list<Backing*> pending; pending.push_back(backing.get());
      if (!backing->hrx && !content.buffer.bytes) {
        content.buffer.bytes = static_cast<char*>(sass_alloc_memory(1));
        if (!content.buffer.bytes) return SASS_VFS_OUT_OF_MEMORY;
        content.buffer.release = NULL; content.buffer.release_cookie = NULL;
      }
      status = room(vfs, loaded_size);
      if (status != SASS_VFS_OK) return status;
      if (backing->hrx) { backing->archive = loaded_archive; loaded_archive = NULL; }
      else {
        backing->bytes = content.buffer.bytes; content.buffer.bytes = NULL;
        backing->release = content.buffer.release; backing->release_cookie = content.buffer.release_cookie;
        content.buffer.release = NULL; content.buffer.release_cookie = NULL;
      }
      backing->size = loaded_size; backing->loaded = true;
      vfs->lru.splice(vfs->lru.end(), pending); backing->lru = --vfs->lru.end();
      vfs->bytes += backing->size;
    } else vfs->lru.splice(vfs->lru.end(), vfs->lru, backing->lru);
    std::unique_ptr<SassVfsView> view(new SassVfsView);
    view->backing = backing;
    if (backing->hrx) view->data = sass_hrx_get_content(backing->archive, it->second.index, &view->length);
    else { view->data = backing->bytes; view->length = backing->size; }
    if (!view->data) return SASS_VFS_LOAD_FAILED;
    ++backing->pins; *out = view.release();
    return SASS_VFS_OK;
  } catch (const std::bad_alloc&) { return SASS_VFS_OUT_OF_MEMORY; } catch (...) { return SASS_VFS_INTERNAL_ERROR; }
}
/* Return borrowed bytes from a pinned view. */
const char* ADDCALL sass_vfs_get_view_data(const struct SassVfsView* view) { return view ? view->data : NULL; }
/* Return the byte length of a pinned view. */
size_t ADDCALL sass_vfs_get_view_length(const struct SassVfsView* view) { return view ? view->length : 0; }
/* Release a view and unpin its backing. */
void ADDCALL sass_vfs_release(struct SassVfsView* view) { if (view) { --view->backing->pins; delete view; } }
/* Evict a reloadable unpinned backing without unregistering it. */
enum SassVfsStatus ADDCALL sass_vfs_discard(struct SassVfs* vfs, const char* path) {
  if (!vfs || !path) return SASS_VFS_INVALID_ARGUMENT;
  try {
    const std::string resolved = resolve(vfs, path);
    SassVfs* owner = explicit_owner(vfs, resolved);
    if (owner) vfs = owner;
    std::map<std::string, Entry>::iterator it = vfs->entries.find(resolved);
    if (it == vfs->entries.end()) return SASS_VFS_NOT_FOUND;
    Backing& backing = *it->second.backing;
    if (backing.pins) return SASS_VFS_PINNED;
    if (!backing.reloadable()) return SASS_VFS_INVALID_ARGUMENT;
    if (backing.loaded) drop(vfs, backing);
    return SASS_VFS_OK;
  } catch (const std::bad_alloc&) { return SASS_VFS_OUT_OF_MEMORY; } catch (...) { return SASS_VFS_INTERNAL_ERROR; }
}
/* Return the total resident payload bytes. */
size_t ADDCALL sass_vfs_get_loaded_bytes(const struct SassVfs* vfs) { return vfs ? vfs->bytes : 0; }
/* Return the number of resident backings. */
size_t ADDCALL sass_vfs_get_loaded_files(const struct SassVfs* vfs) { return vfs ? vfs->lru.size() : 0; }
/* Return a static description of the status. */
const char* ADDCALL sass_vfs_get_status_message(enum SassVfsStatus status) {
  switch (status) {
    case SASS_VFS_OK: return "success";
    case SASS_VFS_INVALID_ARGUMENT: return "invalid VFS argument";
    case SASS_VFS_NOT_FOUND: return "VFS path not registered";
    case SASS_VFS_EXISTS: return "VFS path already registered";
    case SASS_VFS_LOAD_FAILED: return "VFS provider failed";
    case SASS_VFS_LIMIT: return "VFS cache limit exceeded";
    case SASS_VFS_PINNED: return "VFS content is pinned";
    case SASS_VFS_OUT_OF_MEMORY: return "VFS out of memory";
    case SASS_VFS_INTERNAL_ERROR: return "VFS internal error";
    case SASS_VFS_DENIED: return "read denied by compiler policy";
    default: return "VFS internal error";
  }
}
}
