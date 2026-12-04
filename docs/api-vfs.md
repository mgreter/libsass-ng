## Virtual filesystem

The optional native spec runner (`bin/test-specs`, or `bin\test-specs.exe`
on Windows) uses this public API. See the [native runner guide](../Readme.md#native-sass-spec-runner).

Include `<sass/vfs.h>` or `<sass.h>`. `sass_vfs_create()` sets a 64 MiB payload
limit and 1024 resident backings: bounded defaults suitable for ordinary Sass
projects, not a process memory budget. Configure other values after creation
with `sass_vfs_set_byte_limit`, `sass_vfs_set_file_limit`, `sass_vfs_set_base`,
`sass_vfs_set_duplicate_policy`, `sass_vfs_set_warning`, and
`sass_vfs_set_disk_fallback`; zero limits mean unlimited. Defaults are strict
duplicates, no warning callback and disabled disk fallback.
The captured base defaults to the current directory and is not a sandbox.
Set the base before attaching a compiler: attachment captures it as the compiler's
default work directory. Relative paths resolve against it. ASCII path letters compare case-insensitively
on Windows. `sass_vfs_set_base` must precede registrations and cached fallback
entries; otherwise it returns `SASS_VFS_EXISTS`.

Every option has `sass_vfs_get_*` and `sass_vfs_set_*` accessors: base, byte
limit, file limit, duplicate policy, warning callback/cookie and disk fallback.
Set the warning callback before enabling WARN; it cannot be cleared while WARN
is selected. WARN and ALLOW replace existing registrations; STRICT rejects
collisions. Pinned affected backings cannot be replaced. Disabling disk fallback
removes cached fallback entries and fails with `SASS_VFS_PINNED` if any is pinned.
Changing limits preflights pinned backings: if they cannot fit, it returns
`SASS_VFS_PINNED` and changes nothing; otherwise it evicts unpinned LRU backings
as needed. Getters for resident payload and backing count report current usage.

### Parent overlays

`sass_vfs_set_parent(child, parent)` installs a borrowed parent, or NULL to
remove it. Configure each link before that VFS has registrations or cached
fallback entries and before a compiler attaches to it or a descendant; attachment
permanently freezes parent configuration throughout the chain. Cycles, including
self-parenting, return `SASS_VFS_INVALID_ARGUMENT`; a frozen or populated child
returns `SASS_VFS_EXISTS`. Parents must outlive children, their views and attached
compilers. Synchronize all access across the entire chain.

Lookup canonicalizes against the requesting child's base once, then searches exact
keys child-first through its ancestors. Parent bases are not applied again.
Duplicate policy is local, so a child may shadow a parent even under STRICT. All
explicit registrations take precedence over disk fallback, including previously
cached fallback entries. Only the requesting child's fallback flag and base govern
disk lookup and caching; ancestor fallback entries are not inherited. Failure or
limits at a selected registration do not retry an ancestor or disk. No directory
shadowing, tombstones, or merged budgets are provided.

Inherited views pin the original owner's backing; its LRU and limits apply,
and its resident counters alone include that backing. `sass_vfs_discard` selects
the same visible registration and discards it in its owner (or the requesting
child's cached fallback). Cache and limit setters remain local. Register all
sources and configure fallback before compilation: modifying a namespace during
compilation can invalidate compiler lookup caches.

`sass_vfs_register(vfs, path, cookie, loader)` registers a file without loading
it. A NULL loader reads the registered path from disk relative to the VFS base,
independently of disk fallback. Missing/unreadable explicitly registered files
return `SASS_VFS_LOAD_FAILED`; a registered failure never triggers fallback.
The loader cookie is borrowed and must outlive the registration. A loader fills a
`SassVfsBuffer` (`bytes`, `length`, `release`, `release_cookie`), initialized by
the VFS to zero. Any non-NULL `bytes` output transfers to the VFS even when the
loader returns an error or the cache rejects the result. It is released exactly
once with the supplied per-buffer callback and cookie, or with
`sass_free_memory` when `release` is NULL. This applies to failed callbacks as
well as successful buffers evicted later. Do not retain or free a transferred
buffer. The callback cookie belongs to that buffer; it is distinct from the
borrowed loader cookie. Keep the release cookie valid until the VFS invokes
its releaser. Bytes need not be NUL-terminated and may contain NUL; a NULL
pointer is allowed for zero-length data, while nonzero length with NULL is
invalid.

`sass_vfs_file_copy(vfs, path, bytes, length, loader_cookie, loader)` copies
exactly `length` bytes and leaves the caller's source untouched. With a loader,
the copied bytes may be evicted and reloaded; without one, the initial copy stays
resident and cannot be evicted or discarded, even when limits are reached.
Such a permanent entry counts against both limits. Operations that would need
to evict it return `SASS_VFS_LIMIT` without changing the cache.

`sass_vfs_file_take(vfs, path, buffer, loader_cookie, loader)` has the same
reload behavior but accepts an owned `SassVfsBuffer`. Ownership transfers only
when registration returns `SASS_VFS_OK`; on any failure the caller retains the
pointer and its release responsibility; keep its release cookie valid until
that buffer is released. A successful no-loader take is permanent. Both
registration calls preserve the input's exact byte length and support
non-terminated and embedded-NUL content.

`sass_vfs_file_borrow` registers caller-owned bytes without modification or
release. They must remain valid and unchanged until eviction, replacement or
VFS deletion, and until all views are released. Without a reload loader the
backing is non-evictable and counts against byte and file limits. Pinned
backings cannot be replaced or discarded. Failed registration retains no
reference. The optional legacy reload loader provides owned output.

`sass_vfs_register_content_loader` distinguishes `SASS_VFS_BUFFER_OWNED`
from `SASS_VFS_BUFFER_BORROWED` for each output. Owned non-NULL output
transfers even on loader failure and is released once with its callback or
`sass_free_memory`; borrowed output is never released, including on failure.
Successful borrowed output remains valid until eviction, replacement or VFS
deletion and all views are released. Automatic eviction has no notification;
keep bytes until an explicit discard or replacement succeeds, or VFS deletion,
unless the application can otherwise establish that eviction occurred. An invalid ownership value is rejected
without transfer. Reloading invokes the loader again. Release callbacks and
cookies must remain valid until release; callbacks must not throw. Paths are
copied; payloads are length-aware and may contain NUL.

`sass_vfs_mount_hrx(vfs, virtual_path, source_path, archive, cookie, loader,
destroy)` registers archive members below the virtual path transactionally.
On success ownership of archive and cookie transfers to the VFS; on failure the
caller retains both. A non-NULL loader returns a newly owned archive; any non-NULL
output transfers even on failure. With NULL loader, `source_path` is required
and names the physical archive to read on reload, independently of the virtual
mount. It resolves relative to the VFS base. Reloaded archives must retain the
same ordered paths and directory flags; applications needing immutable contents
must check source identity in a custom loader. The optional destroy callback runs
once when the last registered member is replaced or the VFS is deleted; empty
mounts retain the cookie until deletion. Do not mutate a mounted archive.

`sass_vfs_acquire` returns a pinned view, released by `sass_vfs_release` before
VFS deletion. Archive member views borrow the archive's bytes directly: all
members share a pin count and LRU position. Discarding any member discards the
whole unpinned archive; a pinned sibling prevents discard, eviction and
replacement. An initial archive that cannot fit is immediately evicted; later
acquisition fails if it still cannot fit. Otherwise the cache evicts the least
recently used unpinned reloadable backing. Permanent no-loader content cannot be
evicted or discarded; discarding it returns `SASS_VFS_INVALID_ARGUMENT`, and a
limit change that cannot fit it fails atomically with `SASS_VFS_LIMIT`. Explicit
registrations override cached disk fallback unless pinned. Enabling fallback
applies only to unregistered misses.

Payload accounting sums file lengths and each archive's complete file content
once, including shadowed members. The file limit and `sass_vfs_get_loaded_files`
count resident backings, not archive members. Metadata, paths, allocator
overhead, temporary read buffers and compiler-owned source copies are excluded.
The parser still applies normal text rules. Attach with `sass_compiler_set_vfs`
before parsing; delete the compiler and views before deleting the VFS. Custom
importers retain precedence. VFS objects and views are not thread-safe; callers
must synchronize them. Callbacks must not reenter the VFS or throw; C++
exceptions are caught at C boundaries. See [the header](../include/sass/vfs.h)
for exact signatures and status codes.

### Example

```C
struct SassVfs* vfs = sass_vfs_create();
if (!vfs) return 1;
if (sass_vfs_set_base(vfs, "fixtures") != SASS_VFS_OK ||
    sass_vfs_register(vfs, "input.scss", NULL, NULL) != SASS_VFS_OK) {
  sass_vfs_delete(vfs);
  return 1;
}
struct SassVfsView* view = NULL;
if (sass_vfs_acquire(vfs, "input.scss", &view) == SASS_VFS_OK) {
  /* Use sass_vfs_get_view_data(view) and sass_vfs_get_view_length(view). */
  sass_vfs_release(view);
}
sass_vfs_delete(vfs);
```
