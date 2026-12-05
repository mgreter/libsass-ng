# Imports and entry points

A `SassImport` describes a stylesheet entry point or content returned by an
[importer](api-importer.md). Create a file entry with
`sass_make_file_import(path)`, a stdin entry with `sass_make_stdin_import(path)`,
or an in-memory entry with a length-aware content constructor. File and stdin
constructors can fail; check their returned pointers. The file is read during
compilation, not when the file import is created.

```c
struct SassImport *input = NULL;
const char source[] = "a { color: red; }";
if (sass_make_content_import_copy(source, sizeof source - 1,
                                  "input.scss", &input) != SASS_CONTENT_OK) {
  /* Report the failure; do not attach input. */
}
```

Attach a successful import with `sass_compiler_set_entry_point`, then call
`sass_delete_import` on the caller's reference. See the [complete compiler
example](api-compiler-example.md) for initialization, cleanup and diagnostics.
AUTO syntax is inferred from the path; set an explicit syntax with
`sass_import_set_syntax` when necessary.

## Content and lifetime

`sass_make_content_import_copy`, `_borrow` and `_take` accept byte lengths.
`sass_make_import_copy`, `_borrow` and `_take` additionally accept import and
absolute paths, separate source-map bytes and a syntax. Input is copied into
terminated storage before return. Copy and borrow leave ownership with the
caller and need the bytes only until return. Take releases each non-NULL input
on success, but not on failure; source and map must be distinct allocations.
A `SassBuffer` with no release callback uses `sass_free_memory`. Embedded NUL is
rejected, as are NULL bytes with nonzero length. A NULL, zero-length content
import is empty; for `sass_make_import_*`, NULL source or map means absent.
Paths are copied. Source maps attached to imports are stored but are not used
as upstream maps by the compiler.

`sass_import_set_error_message_copy`, `_borrow` and `_take` follow the same
ownership rules. NULL with zero length clears the message; non-NULL empty input
sets an empty message.

An import list takes ownership on `sass_import_list_push` or `emplace`;
`shift` returns ownership to the caller. Deleting a list releases the imports
still in it. Consult [content ownership](api-content.md) and
[`sass/import.h`](../include/sass/import.h) for exact status and lifetime rules.
