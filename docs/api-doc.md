## Introduction

LibSass C-API is designed as a functional API; every access on the C-API is a
function call. This has a few drawbacks, but a lot of desirable characteristics.
The most important one is that it reduces the API surface to simple function calls.
Implementors do not need to know how internal structures look, so we are free
to adjust them as we see fit, as long as the functional API stays the same.

Under the hood, LibSass uses advanced C++ code (c++11 being the current target), so
you will need a modern compiler and also link against c++ runtime libraries. This poses
some issues in regard of portability and deployment of precompiled binary distributions.

The API has been split into a few categories which come with their own documentation:

- [Sass Basics](api-basics.md) - Further details and information about the C-API
- [Sass Compiler](api-compiler.md) - Trigger and handle the main Sass compilation
- [Sass Imports](api-import.md) - Imports to be loaded and parsed by LibSass
- [Sass Values](api-value.md) - Exchange Sass values between LibSass and implementors
- [Sass Functions](api-function.md) - Get invoked by LibSass for function statements
- [Sass Importers](api-importer.md) - Get invoked by LibSass for @import statements
- [Sass Variables](api-variable.md) - Query or update existing scope variables
- [Sass Traces](api-traces.md) - Access to traces for debug information
- [Sass Error](api-error.md) - Access to errors for debug information

### HRX archives

`sass_hrx_parse` parses a UTF-8 [HRX](https://github.com/google/hrx) archive
from a byte buffer without touching the filesystem. Check its status and byte
error offset before accessing the returned handle. The archive owns the paths
and contents returned by the indexed accessors; content lengths are explicit
and may include NUL bytes. Directories are separate entries, and comments are
not returned. Duplicate paths in parsed archives produce one warning per repeat;
the last entry wins. Query `sass_hrx_warning_count`, `sass_hrx_warning_path`,
and `sass_hrx_warning_offset` and report these warnings to users. File/ancestor
conflicts remain errors. The warning path is borrowed until archive deletion.
`sass_hrx_add` still rejects duplicate paths. Release the handle with
`sass_hrx_delete`. Create an empty handle by parsing an empty input, add validated
entries with `sass_hrx_add`, and write an archive with `sass_hrx_serialize`.
Serialization chooses a collision-free
boundary and preserves file bytes, but does not preserve comments. Release the
serialized buffer with `sass_free_memory`.

The API does not extract files or apply host-specific filesystem safety rules;
consumers that write entries must also defend against symlinks, existing files
and platform path aliases.

### Basic usage

First you will need to include the header file!
This will automatically load all LibSass headers!

```C
#include <sass.h>
```

## Basic C Example

```C
#include <stdio.h>
#include <sass.h>

int main() {
  puts(libsass_version());
  return 0;
}
```

### Compile and link against LibSass

```bash
gcc -Wall version.c -lsass -o version && ./version
```

## More code examples

- [Sample code for Sass Compiler](api-compiler-example.md)
- [Sample code for Sass Function](api-function-example.md)
- [Sample code for Sass Importer](api-importer-example.md)
- [Sample code for Sass Value](api-value-example.md)

## Compiler entry points

LibSass parsing starts with an entry point, which can either be a
file or some text you provide directly. Relative includes are
resolved against the current (virtual) working directory. Entry
points must be of type `struct SassImport*` and can be created
via different constructor functions:

- `sass_make_file_import("styles.scss"); // loads the file`
- `sass_make_stdin_import("styles.scss"); // reads from stdin`
- `sass_make_content_import(text, "styles.scss"); // uses text`
- `sass_make_import(imp_path, abs_path, source, srcmap, format);`

Remember that `SassImport` must be freed via `sass_delete_import`.

**Building a compiler**

  // Create the main compiler object
  struct SassCompiler* compiler = sass_make_compiler();
  // Check terminal capabilities (useful for CLI tools)
  sass_compiler_autodetect_logger_capabilities(compiler);
  // Create a file-import entry point (without input file-name)
  struct SassImport* import = sass_make_content_import("foo{bar:baz}", 0);
  // Set import syntax since input has no file extension
  sass_import_set_syntax(import, SASS_IMPORT_SCSS);
  // Tell compiler which entry point to load
  sass_compiler_set_entry_point(compiler, import);
  // We are done with this (ref-counted) import
  sass_delete_import(import);
  // Execute compiler and print/write results
  sass_compiler_execute(compiler, false);
  // Get result code after all compilation steps
  int status = sass_compiler_get_status(compiler);
  // Clean-up compiler, we're done
  sass_delete_compiler(compiler);
  // exit status
  return status;

## Memory handling and life-cycles

The C-API mandates that you have one delete/free call for every make call. Internally
LibSass sometimes utilizes reference counting, but you still need to call the appropriate
`sass_delete` function for every object you own. APIs that return a `char*` also need
the returned memory to be freed by `sass_free_c_string`. A few APIs also allow
implementors to take over ownership of some data. Otherwise this data is attached
to the life-time of the main Compiler object. Although reference counted objects
will stay alive, even after you've called `sass_delete_compiler`.

```C
// Allocate a memory block on the heap of (at least) [size].
// Make sure to release to acquired memory at some later point via
// `sass_free_memory`. You need to go through my utility function in
// case your code and my main program don't use the same memory manager.
void* sass_alloc_memory(size_t size);

// Allocate a memory block on the heap and copy [string] into it.
// Make sure to release to acquired memory at some later point via
// `sass_free_memory`. You need to go through my utility function in
// case your code and my main program don't use the same memory manager.
char* sass_copy_c_string(const char* str);

// Deallocate libsass heap memory
void sass_free_memory(void* ptr);
void sass_free_c_string(char* ptr);
```

## Miscellaneous API functions

```C
// Change the virtual current working directory
void sass_chdir(const char* path);

// Prints message to stderr with color for windows
void sass_print_stdout(const char* message);
void sass_print_stderr(const char* message);

// Get compiled LibSass version
const char* libsass_version(void);

// Implemented sass language version
// Hardcoded version 3.9 for time being
const char* libsass_language_version(void);
```

## Miscellaneous API enums

```C
// Different render styles
enum SassOutputStyle {
  SASS_STYLE_NESTED,
  SASS_STYLE_EXPANDED,
  SASS_STYLE_COMPACT,
  SASS_STYLE_COMPRESSED,
  // only used internally!
  SASS_STYLE_TO_CSS
};

// Type of parser to use
enum SassImportSyntax {
  SASS_IMPORT_AUTO,
  SASS_IMPORT_SCSS,
  SASS_IMPORT_SASS,
  SASS_IMPORT_CSS,
};

// Config how to produce source-map
enum SassSrcMapMode {
  // Don't render any source-mapping.
  SASS_SRCMAP_NONE,
  // Only render the `srcmap` string.
  // The `footer` will be `NULL`.
  SASS_SRCMAP_CREATE,
  // Write srcmap link into `footer`
  SASS_SRCMAP_EMBED_LINK,
  // Embed srcmap into `footer`
  SASS_SRCMAP_EMBED_JSON,
};

// State of the compiler object
enum SassCompilerState {
  SASS_COMPILER_CREATED,
  SASS_COMPILER_PARSED,
  SASS_COMPILER_COMPILED,
  SASS_COMPILER_RENDERED,
  SASS_COMPILER_DESTROYED
};
```

## Common Pitfalls

## Error Codes

The `error_code` is integer value which indicates the type of error that
occurred inside the LibSass process. Following is the list of error codes along
with the short description:

* 1: normal errors like parsing or `eval` errors
* 2: bad allocation error (memory error)
* 3: "untranslated" C++ exception (`throw std::exception`)
* 4: legacy string exceptions ( `throw const char*` or `sass::string` )
* 5: Some other unknown exception

Although for the API consumer, error codes do not offer much value except
indicating whether *any* error occurred during the compilation, it helps
debugging the LibSass internal code paths.

## Real-World Implementations

The proof is in the pudding, so we have highlighted a few implementations that
should be on par with the latest LibSass interface version. Some of them may not
have all features implemented!

1. [Perl Example](https://github.com/sass/perl-libsass/blob/master/Sass.xs)
2. [Go Example](https://godoc.org/github.com/wellington/go-libsass#example-Compiler--Stdin)
3. [Node Example](https://github.com/sass/node-sass/blob/master/src/binding.cpp)

## Plugins (experimental)

LibSass can [load plugins](dev-plugins.md) from directories. Just define `plugin_path`
on context options to load all plugins from the directories. To implement plugins,
please consult the following example implementations.

- https://github.com/mgreter/libsass-glob
- https://github.com/mgreter/libsass-math
- https://github.com/mgreter/libsass-digest

### Virtual filesystem

`#include <sass/vfs.h>` provides an optional, non-owning filesystem attached to
one compiler with `sass_compiler_set_vfs` before parsing. Create it using
`sass_vfs_create(byte_limit, file_limit)` and delete it after the compiler and
all acquired views are released. Zero limits mean unlimited. Register each path
using `sass_vfs_register`, a per-path cookie, a loader, and an optional release
callback. Paths are lexically canonicalized; on Windows ASCII path letters
compare case-insensitively. Registration and existence checks do not call the
loader. The default constructor captures the current directory as its immutable
base, rejects duplicate registrations and disables disk fallback.

`sass_vfs_create_with_options` accepts an optional base, duplicate policy,
warning callback and cookie, and an opt-in disk-fallback flag. Relative bases
resolve against the current directory at construction; relative registrations
and lookups resolve against the captured base, which is **not a sandbox**.
The compiler uses that base by default; an explicit compiler work directory
continues to override it. Strict duplicate policy rejects collisions; warning
and allow policies replace the old registration, with warning requiring a
callback. Replacing pinned content fails with `SASS_VFS_PINNED`. An explicit
registration overrides a cached disk fallback unless pinned.

When enabled, disk fallback only applies to unregistered misses, never to a
registered provider failure. Disk bytes use the same cache, accounting and limits.
Without a VFS disk lookup is unchanged. Direct content imports remain supported
and may resolve imports in the VFS. Custom importers retain their normal precedence.

A successful loader supplies a pointer and explicit byte length, which may contain
NUL and need not be terminated. The VFS copies the bytes; its release callback,
if present, runs once for any non-NULL supplied pointer even when copying or a
limit fails. Without a release callback, the provider owns the buffer. Per-file
registration cookies and all callback code must outlive the VFS. Callbacks must
not reenter or concurrently mutate the same VFS; it and its views are not
thread-safe. C++ callbacks
must not throw; exceptions are caught at the API boundary and reported as errors.

`sass_vfs_mount_hrx(vfs, path, archive, cookie, loader, destroy)` registers the
archive's files below `path` transactionally. On success the VFS owns `archive`
and the cookie; on failure the caller retains both. A reload callback is required;
it returns a newly owned `SassHrx` via its output parameter. Any non-NULL archive
returned by the callback is consumed even on error. Reloaded archives must have
the same ordered paths and directory flags as the original or loading fails.
Applications that also require immutable contents must check their own source
identity in the callback. The optional destroy callback runs once when the last
registered member is replaced or the VFS is deleted. Do not mutate a mounted
archive. Empty mounts retain the cookie until VFS deletion. Collisions use the
same policy as file registrations, and any pinned affected group rejects the
entire mount. Paths that alias within an archive are always rejected.

`sass_vfs_acquire` returns a pinned view, released by `sass_vfs_release`.
Archive member views borrow the archive's bytes directly: all members share a
pin count and LRU position. Discarding any member discards the whole unpinned
archive; a pinned sibling prevents discard, eviction, and replacement. A reload
loads one whole archive. Initial mounts exceeding capacity, or unable to fit due
to pinned groups, immediately evict the newly owned archive; a later acquire
returns `SASS_VFS_LIMIT` if it still cannot fit. Otherwise the cache evicts the
least recently used unpinned backing. Releasing a view is mandatory before
VFS deletion. Registered provider errors never trigger disk fallback.

The byte limit counts file payload lengths and, for an HRX backing, the sum of
all its file-content lengths once, including any subsequently shadowed members.
The file limit and `sass_vfs_loaded_files` count resident **backings**: an
archive is one, regardless of its member count; a normal or disk file is one.
This changes the meaning of the file count for mounted archives. Metadata,
archive paths, allocator overhead, temporary reload buffers, provider-owned
buffers, and compiler-owned NUL-terminated (and possibly UTF-16-decoded) source
copies are excluded, so these limits are not a process-memory budget. The parser
still applies normal text rules, including embedded NULs; byte-preserving acquire
is not a binary Sass parser. All API errors are explicit `SassVfsStatus` values;
compiler loading errors become compiler errors. No callback exception escapes.
