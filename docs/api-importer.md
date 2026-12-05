# Custom importers

A custom importer lets the host resolve legacy Sass `@import` requests, for example from an in-memory store or through a path-rewrite rule. Include `<sass/compiler.h>` and `<sass/importer.h>`, create an importer with `sass_make_importer(callback, priority, cookie)`, and register it with `sass_compiler_add_custom_importer`.

The compiler takes ownership of a registered importer and releases it when the compiler is deleted. Do not delete it after registration. LibSass does not own the cookie; keep it, and the callback code it refers to, valid until the compiler is deleted. The callback receives the requested URL, the importer descriptor, and the compiler. Retrieve application state with `sass_importer_get_cookie(importer)`. The callback is not passed a parent-path parameter.

## Callback results

The callback returns a `SassImportList*`:

- Return NULL to decline this URL and let the next importer try it. If all importers decline, LibSass uses its normal import resolution.
- Return a non-NULL empty list to claim the request while importing no files. This prevents later importers and normal fallback from handling it.
- Return a non-empty list to provide one or more imports. The entries are processed in queue order. Multiple entries let one URL expand to several stylesheets.

Registered importers are called from highest priority to lowest; equal-priority ordering is unspecified. Once an importer returns a list (even an empty one), later importers are not consulted for that request.

Each list entry can provide loaded source or a path for LibSass to resolve. `sass_make_content_import_copy(content, length, path, &entry)` is convenient for loaded content; its `path` identifies the source. Use `sass_make_import_copy` when you need separate import and resolved paths, an explicit syntax, or a source map. An entry made with `sass_make_file_import(path)` is a path-only request. A path-only entry is resolved through normal file lookup; missing or ambiguous matches fail the compilation.

To stop resolution with an importer-specific error, set an entry's error message with `sass_import_set_error_message_copy`. Returning that entry makes the import fail with the supplied message. A NULL return is not an error result; it means “try the next resolver.”

## Scope and compatibility

Custom importers handle Sass `@import`, not module-system `@use` or `@forward`. Plain CSS imports such as `@import url(...)` are not dispatched to the custom importer. This API does not provide a parent path argument to the callback; use the compiler's regular resolution for returned paths, or include suitable resolved paths/source in the import entry.

## Ownership

The importer owns the list and any entries until it returns. `sass_import_list_push` transfers each pushed import to the list; do not delete a pushed entry. After callback return, LibSass consumes entries and deletes the list, including any entries left unconsumed after an error. When calling `sass_import_list_shift` yourself, ownership of the removed import returns to the caller, which must delete it or transfer it elsewhere.

The length-aware import constructors copy source and source-map content. Their `_borrow` variants also copy before returning. `_take` variants release the supplied `SassBuffer` only on success; on failure the caller retains it. Content APIs reject embedded NUL bytes and report the reason with `SassContentStatus`. Do not throw exceptions across the C callback boundary.

## Example

See [the custom-importer example](api-importer-example.md).

## Relevant API

```c
#include <sass/compiler.h>
#include <sass/importer.h>

struct SassImportList* (*SassImporterLambda)(
  const char* url, struct SassImporter* importer,
  struct SassCompiler* compiler);
struct SassImporter* sass_make_importer(
  SassImporterLambda lambda, double priority, void* cookie);
void sass_compiler_add_custom_importer(
  struct SassCompiler* compiler, struct SassImporter* importer);
```

See `<sass/import.h>` for import constructors, error messages, list operations, and deletion functions.
