# Virtual filesystem (VFS)

The public VFS API (`<sass/vfs.h>`, also included by `<sass.h>`) lets a host register source bytes and expose them to LibSass by path. It is also used by the optional native Sass spec runner. A VFS is a bounded, in-process source cache—not a filesystem sandbox or a process memory limit.

## Create and configure

`sass_vfs_create()` sets a 64 MiB payload limit, a limit of 1024 resident backings, strict duplicate handling, and disabled disk fallback. Its base is the current working directory. The base is not a security boundary. Set a different base with `sass_vfs_set_base()` before adding registrations or cached fallback entries; pass NULL to restore the current working directory. Relative registration and lookup paths are resolved against that base. On Windows, ASCII path letters are compared case-insensitively.

Both configured limits can be changed with `sass_vfs_set_byte_limit()` and `sass_vfs_set_file_limit()`; zero means unlimited. The byte limit counts payload bytes (a mounted archive's file contents are counted once); the file limit counts resident backings, not paths or archive members. An archive is one backing. Metadata, paths, allocator overhead, temporary read buffers, and compiler-owned source copies are not included. Get current local resident usage with `sass_vfs_get_loaded_bytes()` and `sass_vfs_get_loaded_files()`.

Reloadable, unpinned backings are evicted least-recently-used to make room. Limit changes preflight evictions: if pinned backings prevent the new limit, the call returns `SASS_VFS_PINNED` without changing the cache; if non-evictable backings prevent it, it returns `SASS_VFS_LIMIT`, also without changing the cache. A memory-backed registration without a reload loader is permanent: it cannot be evicted or discarded and can cause later operations or limit reductions to fail.

Duplicate handling is local to a VFS. The default `SASS_VFS_DUPLICATE_STRICT` rejects collisions. `SASS_VFS_DUPLICATE_WARN` replaces an existing local registration and calls the configured warning callback; install the callback with `sass_vfs_set_warning()` before selecting WARN. The callback cannot be cleared while WARN is selected. `SASS_VFS_DUPLICATE_ALLOW` replaces without warning. Pinned backings cannot be replaced. Parent registrations do not count as local duplicates, so a child can shadow a parent even with STRICT selected.

`sass_vfs_set_disk_fallback(vfs, true)` allows an unregistered miss to be read from disk and cached. Fallback is disabled by default. Disabling it removes cached fallback entries and returns `SASS_VFS_PINNED` without changing the cache if any such entry is pinned. It is independent of explicitly registering a path with `sass_vfs_register()` and a NULL loader: that registration always reads the named file from disk relative to the VFS base. Explicit registrations take precedence over fallback, including cached fallback entries.

## Register files and manage ownership

Paths are copied by registration. Payloads are length-aware: bytes need not be NUL-terminated and may contain NUL. NULL data is valid only for a zero-length payload.

| API | Initial bytes | Ownership and reload behavior |
| --- | --- | --- |
| `sass_vfs_register(vfs, path, cookie, loader)` | Loaded when acquired | A non-NULL loader supplies data on demand. A NULL loader reads `path` from disk relative to the VFS base. The loader cookie is borrowed. |
| `sass_vfs_file_copy(vfs, path, bytes, length, cookie, loader)` | Copied by the VFS | Caller retains the input. With a loader, the backing can be evicted and loaded again. Without one, the copy is permanent and non-evictable. |
| `sass_vfs_file_take(vfs, path, buffer, cookie, loader)` | Supplied as an owned `SassVfsBuffer` | Ownership transfers only when registration returns `SASS_VFS_OK`; on failure the caller retains the buffer and release responsibility. Without a loader, the backing is permanent. |
| `sass_vfs_file_borrow(vfs, path, bytes, length, cookie, loader)` | Borrowed directly | The VFS neither copies nor releases the bytes. Keep them valid and unchanged until eviction, replacement, or VFS deletion, and until every view is released. Without a loader the backing is permanent. |
| `sass_vfs_register_content_loader(vfs, path, cookie, loader)` | Supplied by an extended loader | The loader specifies ownership separately for each result (`SASS_VFS_BUFFER_OWNED` or `SASS_VFS_BUFFER_BORROWED`). |

A legacy `SassVfsLoader` fills a zero-initialized `SassVfsBuffer`. Any non-NULL `bytes` output transfers to the VFS even if the loader returns an error or the result is rejected by cache limits. It is released exactly once using its `release` callback and `release_cookie`, or `sass_free_memory()` when `release` is NULL. Do not free or retain a transferred buffer. The buffer's release cookie is distinct from the borrowed loader cookie and must remain valid until release.

For `SassVfsContentLoader`, owned non-NULL bytes likewise transfer even on loader failure and use the per-result releaser or `sass_free_memory()`. Borrowed output is never released, including on failure, and must remain valid until its backing is discarded, replaced, or the VFS is deleted, and all views are released. Invalid ownership values are rejected without transferring ownership. Automatic eviction has no callback; do not assume borrowed storage can be reused after eviction unless the application can establish that eviction occurred. Reloading calls the loader again.

A registered file whose loader or disk read fails returns `SASS_VFS_LOAD_FAILED`; it does not fall through to a parent or disk fallback. `sass_vfs_exists()` checks whether an entry is available but does not load it.

## Views, discard, and callbacks

Acquire a file with `sass_vfs_acquire()`. On success, the returned view pins the backing; the pointer from `sass_vfs_get_view_data()` is borrowed and valid only while that view is held. Always release the view with `sass_vfs_release()` before deleting its VFS. The compiler's VFS attachment is non-owning, so delete the compiler and release all views before deleting the VFS. A pinned backing cannot be evicted, discarded, or replaced. `sass_vfs_discard()` discards the visible registration in its owning VFS (or a cached fallback entry in the requesting VFS). It returns `SASS_VFS_INVALID_ARGUMENT` for permanent memory-backed content.

Loader cookies, warning cookies, borrowed bytes, and callback code must outlive their use. Release callbacks and loaders must not throw C++ exceptions or reenter the VFS. VFS objects and views are not thread-safe; synchronize every access, including access across parent/child VFS chains. C++ exceptions are caught at the C API boundary, but callers must still check returned statuses. See [`vfs.h`](../include/sass/vfs.h) for status values and signatures.

## Parent overlays

`sass_vfs_set_parent(child, parent)` installs a borrowed parent; pass NULL to remove it. Set the link before the child has registrations or cached fallback entries and before a compiler attaches to the child or any descendant. Attachment freezes parent configuration throughout the chain. Cycles, including self-parenting, return `SASS_VFS_INVALID_ARGUMENT`; a populated or frozen child returns `SASS_VFS_EXISTS`. Parents must outlive their children, their views, and compilers using them.

Lookup resolves a path against the requesting child's base once, then searches exact keys child-first through its ancestors. Parent bases are not applied again. The first matching registration is selected; failure to load it or inability to fit it in cache does not retry an ancestor or disk. Only the requesting child's disk-fallback setting and base govern fallback. Ancestor fallback caches are not inherited. There are no directory overlays, tombstones, or combined budgets.

Inherited views pin the original owner's backing, so that owner's limits, LRU, and resident counters apply. `sass_vfs_discard()` selects the visible registration and discards it in its owner (or discards the requesting child's cached fallback). Cache and limit settings remain local to each VFS. Configure all registrations and fallback before compilation: changing a namespace while compiling can invalidate compiler lookup caches.

## Mount HRX archives

`sass_vfs_mount_hrx(vfs, virtual_path, source_path, archive, cookie, loader, destroy)` registers each archive file below `virtual_path` as one shared backing. The operation is transactional. On success, ownership of `archive` and `cookie` transfers to the VFS; on failure, the caller retains both. The optional destroy callback is called once when the last registered member is replaced or the VFS is deleted. For an empty archive, the cookie remains owned until VFS deletion.

With a non-NULL HRX loader, each reload supplies a newly owned archive; any non-NULL archive output transfers to the VFS even if the loader reports failure. With a NULL loader, `source_path` is required and the physical archive is reloaded from disk relative to the VFS base, independently of `virtual_path`. A reloaded archive must have the same ordered paths and directory flags as the initially mounted archive. If immutable source identity matters, verify it in the loader. Do not mutate an archive after mounting it.

All archive members share one pin count and LRU position. Acquiring one member pins the archive; discarding any member discards the whole archive when unpinned, while a pinned sibling prevents discard, eviction, and replacement. If the initial archive cannot fit, its contents are dropped and will be reloaded on acquisition; that acquisition can fail if it still cannot fit. Payload accounting includes the complete archive's file contents once, including members shadowed by later registrations.

## Compiler read policy

By default, compiler reads retain their existing behavior: without a VFS they use disk, and an attached VFS follows its configured registration and fallback rules. To prevent compiler-managed disk reads, attach the desired VFS first, then call `sass_compiler_set_read_policy(compiler, SASS_READ_VIRTUAL_ONLY)` while the compiler is still new and before parsing, lookups, reads, plugin discovery, output operations, GetOpt stdin, or absolute include paths without a VFS. Check the return value. The policy cannot be removed or replaced, and the VFS cannot be attached, detached, or replaced afterward. An internal failure during a valid installation leaves the compiler unable to read or compile; discard it. Invalid or late calls do not constrain work already performed.

Virtual-only mode never falls back to disk for compiler entry points, imports, lookups, or cooperating plugin reads. Explicit NULL-loader disk registrations and disk-reloadable HRX mounts are unavailable under the policy, including already resident or inherited entries. A NULL-loader HRX mount is also unavailable even when its initial archive was supplied in memory; use an HRX loader for virtual-only access. Such entries are treated as absent by existence queries, while direct reads return `SASS_VFS_DENIED`. Missing virtual entries return `SASS_VFS_NOT_FOUND` without probing disk. An import found only as a denied or unregistered disk path is consequently reported as missing. Explicit virtual registrations continue to shadow fallback. Compiler-managed dynamic plugin discovery is disabled: the void `sass_compiler_load_plugins()` reports denial on stderr, and GetOpt reports an option error. Configure policy before parsing options that could load plugins.

For the stronger best-effort compiler mode, call `sass_compiler_set_no_filesystem()` instead of the read-policy setter, after attaching the VFS and before include paths, reads, lookups, parsing, plugin discovery, GetOpt stdin, or output. It adds denial of compiler output (including stdout) and source-map file writes. Use parse, compile, and render separately and retrieve results through in-memory getters; `execute` attempts output and therefore reports an error after a successful compile. Existing compilation errors are retained without writing an error stylesheet. A failed valid installation is fail-closed; discard the compiler.

`sass_compiler_read_file()` is a policy-aware, read-only byte operation for cooperating plugins. It resolves relative paths against the compiler working directory and follows the same VFS selection and read policy. With an attached VFS, its configured limits apply; without one, this operation applies no VFS byte or file-count limits. On success, the caller owns `buffer.bytes` and must release it with `sass_free_memory()`, even for an empty file. `buffer.length` is exact; bytes may contain NUL and are not promised to be NUL-terminated. On failure, output fields are zeroed.

**Neither read policy is a sandbox.** `SASS_READ_VIRTUAL_ONLY` restricts compiler-managed reads, not independent APIs, direct VFS calls, host-provided bytes, callbacks, custom importers/functions, native plugins, or other processes. `sass_compiler_set_no_filesystem()` also restricts compiler output and stdin, but compiler construction can still query the working directory and runtime facilities can use OS resources. Host callbacks and native code can perform arbitrary I/O; diagnostic fallback may write to stderr. Do not expose unrestricted callbacks or native code to untrusted input. Use operating-system isolation for a process-wide security boundary.

## Example: register and read in-memory source

```c
#include <sass.h>
#include <stdio.h>

int main(void) {
  static const char source[] = "$color: red;\n.example { color: $color; }\n";
  struct SassVfs* vfs = sass_vfs_create();
  struct SassVfsView* view = NULL;
  enum SassVfsStatus status;

  if (!vfs) return 1;
  status = sass_vfs_file_copy(vfs, "input.scss", source, sizeof(source) - 1,
                              NULL, NULL);
  if (status == SASS_VFS_OK)
    status = sass_vfs_acquire(vfs, "input.scss", &view);
  if (status == SASS_VFS_OK) {
    const char* bytes = sass_vfs_get_view_data(view);
    size_t length = sass_vfs_get_view_length(view);
    /* Consume exactly length bytes; the view pins bytes until released. */
    (void)bytes;
    (void)length;
  }

  if (view) sass_vfs_release(view);
  sass_vfs_delete(vfs);
  return status == SASS_VFS_OK ? 0 : 1;
}
```

This no-loader copy is intentionally permanent and consumes the VFS byte and backing limits until VFS deletion. For reloadable data, provide a loader or use `sass_vfs_register()` for a disk-backed registration.
