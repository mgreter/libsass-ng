/* SPDX-License-Identifier: MIT */
#ifndef SASS_C_VFS_H
#define SASS_C_VFS_H
#include <sass/base.h>
#ifdef __cplusplus
extern "C" {
#endif
struct SassVfs;
struct SassVfsView;
enum SassVfsStatus {
  SASS_VFS_OK = 0, SASS_VFS_INVALID_ARGUMENT, SASS_VFS_NOT_FOUND,
  SASS_VFS_EXISTS, SASS_VFS_LOAD_FAILED, SASS_VFS_LIMIT,
  SASS_VFS_PINNED, SASS_VFS_OUT_OF_MEMORY, SASS_VFS_INTERNAL_ERROR
};
typedef enum SassVfsStatus (ADDCALL *SassVfsLoader)(void* cookie, const char** bytes, size_t* length);
typedef void (ADDCALL *SassVfsReleaser)(void* cookie, const char* bytes, size_t length);
ADDAPI struct SassVfs* ADDCALL sass_vfs_create(size_t byte_limit, size_t file_limit);
ADDAPI void ADDCALL sass_vfs_delete(struct SassVfs* vfs);
ADDAPI enum SassVfsStatus ADDCALL sass_vfs_register(struct SassVfs* vfs, const char* absolute_path,
  void* cookie, SassVfsLoader loader, SassVfsReleaser releaser);
ADDAPI enum SassVfsStatus ADDCALL sass_vfs_exists(const struct SassVfs* vfs, const char* absolute_path, bool* exists);
ADDAPI enum SassVfsStatus ADDCALL sass_vfs_acquire(struct SassVfs* vfs, const char* absolute_path, struct SassVfsView** view);
ADDAPI const char* ADDCALL sass_vfs_view_data(const struct SassVfsView* view);
ADDAPI size_t ADDCALL sass_vfs_view_length(const struct SassVfsView* view);
ADDAPI void ADDCALL sass_vfs_release(struct SassVfsView* view);
ADDAPI enum SassVfsStatus ADDCALL sass_vfs_discard(struct SassVfs* vfs, const char* absolute_path);
ADDAPI size_t ADDCALL sass_vfs_loaded_bytes(const struct SassVfs* vfs);
ADDAPI size_t ADDCALL sass_vfs_loaded_files(const struct SassVfs* vfs);
ADDAPI const char* ADDCALL sass_vfs_status_message(enum SassVfsStatus status);
#ifdef __cplusplus
}
#endif
#endif
