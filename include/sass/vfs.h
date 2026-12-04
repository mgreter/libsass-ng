/* SPDX-License-Identifier: MIT */
#ifndef SASS_C_VFS_H
#define SASS_C_VFS_H
#include <sass/base.h>
#ifdef __cplusplus
extern "C" {
#endif
struct SassVfs;
struct SassVfsView;
struct SassHrx;
enum SassVfsStatus {
  SASS_VFS_OK = 0, SASS_VFS_INVALID_ARGUMENT, SASS_VFS_NOT_FOUND,
  SASS_VFS_EXISTS, SASS_VFS_LOAD_FAILED, SASS_VFS_LIMIT,
  SASS_VFS_PINNED, SASS_VFS_OUT_OF_MEMORY, SASS_VFS_INTERNAL_ERROR,
  SASS_VFS_DENIED
};
enum SassVfsDuplicatePolicy { SASS_VFS_DUPLICATE_STRICT = 0, SASS_VFS_DUPLICATE_WARN, SASS_VFS_DUPLICATE_ALLOW };
/* Release a buffer transferred to the VFS. The cookie must remain valid until
 * release; NULL selects sass_free_memory. */
typedef SassBufferRelease SassVfsBufferRelease;
struct SassVfsBuffer {
  char* bytes;
  size_t length;
  SassVfsBufferRelease release;
  void* release_cookie;
};
/* Initialize outputs to zero. A non-NULL bytes output transfers to the VFS,
 * even on failure; it is released with the callback or sass_free_memory. */
typedef enum SassVfsStatus (ADDCALL *SassVfsLoader)(void* cookie, struct SassVfsBuffer* buffer);
/* Extended loader output distinguishes borrowed bytes from transferred bytes.
 * OWNED with NULL release uses sass_free_memory. On any loader return, OWNED
 * bytes transfer to the VFS; BORROWED bytes are never released or modified.
 * Borrowed output must remain valid until its backing is discarded, replaced,
 * or the VFS is deleted, and all views released. The cookie is borrowed.
 * Invalid ownership values are rejected and transfer no ownership. */
enum SassVfsBufferOwnership { SASS_VFS_BUFFER_OWNED = 0, SASS_VFS_BUFFER_BORROWED };
struct SassVfsContent {
  const char* bytes;
  size_t length;
  enum SassVfsBufferOwnership ownership;
  SassBufferRelease release;
  void* release_cookie;
};
typedef enum SassVfsStatus (ADDCALL *SassVfsContentLoader)(void* cookie, struct SassVfsContent* content);
/* Any non-NULL archive output transfers to the VFS, even on failure. */
typedef enum SassVfsStatus (ADDCALL *SassVfsHrxLoader)(void* cookie, struct SassHrx** archive);
typedef void (ADDCALL *SassVfsDestroyCookie)(void* cookie);
typedef void (ADDCALL *SassVfsWarning)(void* cookie, const char* path);
/* Create with 64 MiB/1024 backing defaults, strict duplicates, no fallback. */
ADDAPI struct SassVfs* ADDCALL sass_vfs_create(void);
/* Destroy after compilers and views; callbacks and cookies must remain valid. */
ADDAPI void ADDCALL sass_vfs_delete(struct SassVfs* vfs);
/* Set a borrowed parent before registrations, cached fallback or compiler
 * attachment. Cycles are invalid. Parents outlive children, their views and
 * compilers. Attachment permanently freezes parent links in the whole chain. */
ADDAPI enum SassVfsStatus ADDCALL sass_vfs_set_parent(struct SassVfs* vfs, struct SassVfs* parent);
/* Return the borrowed parent, or NULL. */
ADDAPI struct SassVfs* ADDCALL sass_vfs_get_parent(const struct SassVfs* vfs);
/* The base can change only before any registration or cached fallback entry. */
ADDAPI enum SassVfsStatus ADDCALL sass_vfs_set_base(struct SassVfs* vfs, const char* base);
/* Return the borrowed registration base. */
ADDAPI const char* ADDCALL sass_vfs_get_base(const struct SassVfs* vfs);
/* Limit changes evict unpinned reloadable backings; failure is atomic. */
ADDAPI enum SassVfsStatus ADDCALL sass_vfs_set_byte_limit(struct SassVfs* vfs, size_t limit);
/* Return the configured payload limit. */
ADDAPI size_t ADDCALL sass_vfs_get_byte_limit(const struct SassVfs* vfs);
/* Set the backing limit, evicting unpinned reloadable backings if necessary. */
ADDAPI enum SassVfsStatus ADDCALL sass_vfs_set_file_limit(struct SassVfs* vfs, size_t limit);
/* Return the configured backing limit. */
ADDAPI size_t ADDCALL sass_vfs_get_file_limit(const struct SassVfs* vfs);
/* WARN requires an installed warning callback. */
ADDAPI enum SassVfsStatus ADDCALL sass_vfs_set_duplicate_policy(struct SassVfs* vfs, enum SassVfsDuplicatePolicy policy);
/* Return the registration collision policy. */
ADDAPI enum SassVfsDuplicatePolicy ADDCALL sass_vfs_get_duplicate_policy(const struct SassVfs* vfs);
/* Set the borrowed warning callback and cookie. */
ADDAPI enum SassVfsStatus ADDCALL sass_vfs_set_warning(struct SassVfs* vfs, SassVfsWarning warning, void* cookie);
/* Return the warning callback. */
ADDAPI SassVfsWarning ADDCALL sass_vfs_get_warning(const struct SassVfs* vfs);
/* Return the borrowed warning cookie. */
ADDAPI void* ADDCALL sass_vfs_get_warning_cookie(const struct SassVfs* vfs);
/* Enable or disable lookup of unregistered disk paths. */
ADDAPI enum SassVfsStatus ADDCALL sass_vfs_set_disk_fallback(struct SassVfs* vfs, bool enabled);
/* Return whether disk fallback is enabled. */
ADDAPI bool ADDCALL sass_vfs_get_disk_fallback(const struct SassVfs* vfs);
/* NULL loader reads path from disk relative to base. Cookie is borrowed. */
ADDAPI enum SassVfsStatus ADDCALL sass_vfs_register(struct SassVfs* vfs, const char* path, void* cookie, SassVfsLoader loader);
/* Register a loader with explicit per-result ownership; loader is required. */
ADDAPI enum SassVfsStatus ADDCALL sass_vfs_register_content_loader(struct SassVfs* vfs, const char* path,
  void* cookie, SassVfsContentLoader loader);
/* Register a copy of length bytes. The caller retains its source buffer. An
 * optional loader cookie is borrowed and loader-provided data uses the buffer
 * ownership contract above. Its release cookie must outlive the buffer.
 * Without a loader, this content cannot be evicted or discarded, even when
 * limits are reached; operations requiring that space fail with SASS_VFS_LIMIT. */
ADDAPI enum SassVfsStatus ADDCALL sass_vfs_file_copy(struct SassVfs* vfs, const char* path,
  const void* bytes, size_t length, void* loader_cookie, SassVfsLoader loader);
/* Register owned content. Ownership transfers only on SASS_VFS_OK; on failure
 * the caller retains buffer.bytes and its release responsibility. The loader
 * cookie is borrowed; the release cookie must outlive the buffer. Without a
 * loader, this content has the same non-evictable lifetime as file_copy. */
ADDAPI enum SassVfsStatus ADDCALL sass_vfs_file_take(struct SassVfs* vfs, const char* path,
  struct SassVfsBuffer buffer, void* loader_cookie, SassVfsLoader loader);
/* Register borrowed bytes without copying, mutation or release. The bytes
 * must remain valid and unchanged until eviction, replacement or VFS deletion,
 * and until all views have been released. A loader enables eviction and uses
 * the legacy owned-output contract; without one the backing is non-evictable.
 * Borrowed bytes count toward limits. On failure no reference is retained.
 * NULL bytes are allowed only for zero length. */
ADDAPI enum SassVfsStatus ADDCALL sass_vfs_file_borrow(struct SassVfs* vfs, const char* path,
  const void* bytes, size_t length, void* loader_cookie, SassVfsLoader loader);
/* Mount under virtual_path. With NULL loader, reload from source_path on disk,
 * independently of virtual_path; source_path is required then. On success the
 * archive and cookie transfer; on failure neither does. destroy is optional.
 * Reloaded ordered paths and directory flags must match the initial manifest. */
ADDAPI enum SassVfsStatus ADDCALL sass_vfs_mount_hrx(struct SassVfs* vfs, const char* virtual_path,
  const char* source_path, struct SassHrx* archive, void* cookie, SassVfsHrxLoader loader, SassVfsDestroyCookie destroy);
/* Search exact child-resolved keys child-first; existence never loads them.
 * All explicit registrations precede requesting-child disk fallback. */
ADDAPI enum SassVfsStatus ADDCALL sass_vfs_exists(const struct SassVfs* vfs, const char* path, bool* exists);
/* Acquire pins the owning VFS backing, using its limits and LRU. */
ADDAPI enum SassVfsStatus ADDCALL sass_vfs_acquire(struct SassVfs* vfs, const char* path, struct SassVfsView** view);
/* Return borrowed bytes from a pinned view. */
ADDAPI const char* ADDCALL sass_vfs_get_view_data(const struct SassVfsView* view);
/* Return the byte length of a pinned view. */
ADDAPI size_t ADDCALL sass_vfs_get_view_length(const struct SassVfsView* view);
/* Release a view and unpin its backing. */
ADDAPI void ADDCALL sass_vfs_release(struct SassVfsView* view);
/* Discard the visible backing in its owning VFS; permanent content returns INVALID_ARGUMENT. */
ADDAPI enum SassVfsStatus ADDCALL sass_vfs_discard(struct SassVfs* vfs, const char* path);
/* Local resident payload bytes and backing count; an archive is one backing. */
ADDAPI size_t ADDCALL sass_vfs_get_loaded_bytes(const struct SassVfs* vfs);
/* Return the number of resident backings. */
ADDAPI size_t ADDCALL sass_vfs_get_loaded_files(const struct SassVfs* vfs);
/* Return a static description of the status. */
ADDAPI const char* ADDCALL sass_vfs_get_status_message(enum SassVfsStatus status);
#ifdef __cplusplus
}
#endif
#endif
