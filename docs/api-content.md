## C API content ownership inventory

This inventory covers the public headers included by `sass.h`. Content means
source text, source maps, HRX bytes, virtual file bytes, and Sass string or
diagnostic payloads; it does not mean paths, names, options or opaque handles.
The legacy functions retain their documented ABI and ownership contracts.

| Header and payload surface | Status and ownership APIs |
| --- | --- |
| `hrx.h`: archive parsing and entry contents | `sass_hrx_parse_copy/take/borrow`, `sass_hrx_add_copy/take/borrow`. Length-aware and NUL-safe; eager copies. [HRX details](api-hrx.md). |
| `vfs.h`: `sass_vfs_file_copy`, `sass_vfs_file_take`, loader outputs | `sass_vfs_file_borrow` and `sass_vfs_register_content_loader`; explicit ownership on each new loader result. Legacy loader buffers remain transferred. [VFS details](api-vfs.md). |
| `import.h`: `sass_make_content_import`, `sass_make_import` source and source-map | `sass_make_content_import_copy/take/borrow`, `sass_make_import_copy/take/borrow`. Eager copies; embedded NUL rejected. [Import details](api-import.md). |
| `import.h`: `sass_import_set_error_message` | `sass_import_set_error_message_copy/take/borrow`; eager copy and embedded NUL rejection. |
| `values.h`: `sass_make_string`, `sass_make_error`, `sass_make_warning`; `sass_string_set_value`, `sass_error_set_message`, `sass_warning_set_message` | Each has `_copy`, `_take`, and `_borrow` variants. Eager copies; embedded NUL rejected. [Value details](api-value.md). |
| `traces.h`, `error.h`, `compiler.h` | Content getters return results, not input payloads. Compiler entry-point attachment takes a reference to an opaque import, not a byte buffer. |
| `function.h`, `importer.h`, `variable.h` | Function signatures, import URLs, and variable names are identities; callback results are opaque values/import lists with their existing reference ownership. |
| `getopt.h` | Command-line arguments, option names, descriptions and defaults configure the option parser; they are not Sass or archive payloads. |
| `compiler.h`, `vfs.h`, `hrx.h`, `import.h` paths | Include paths, source-map paths/roots, working/base directories, file paths and archive entry paths identify resources or configure output; they are not transferred as payloads. |
| `values.h` numeric units | Units identify numeric semantics, rather than carrying string value content. |
| `base.h` | Allocation/copy/free helpers already state their purpose; `sass_print_stdout` and `sass_print_stderr` synchronously print a C string and retain no content. |
| `enums.h`, `fwdecl.h`, `version.h`, `sass.h` | No additional input content API. |

### General lifetime rules

| Mode | Caller retains? | Release and failure behavior |
| --- | --- | --- |
| copy | Yes | The implementation copies the specified bytes. Caller may reuse them after return. |
| borrow | Yes | The implementation never frees or modifies the input. Eager HRX, import and value operations need it only through the call; VFS may retain it until eviction, replacement or deletion and all views are released. |
| take | Only on failure | Ownership transfers on successful new calls. `SassBuffer` carries bytes, length, release callback and cookie. A NULL callback uses `sass_free_memory`; a non-NULL callback is invoked once with the original pointer and length. Keep callback and cookie valid until release; callbacks must not throw. |

VFS loaders additionally support `SassVfsBuffer`, preserved for ABI
compatibility, and `SassVfsContent` for explicit per-output ownership. Unlike a
new take call, a loader's non-NULL owned result transfers even if the loader
returns failure or the cache cannot retain it. See the VFS documentation for
pins, reloads, replacement and permanent entries. Empty inputs, embedded NUL,
status values, source-map behavior and the legacy import exception are specified
in the individual API pages and headers.
