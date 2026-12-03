
## LibSass import C-API

Imports on the C-API side can either be used as compilation entry points or
imports returned from custom importers/headers. They represent a loadable
resource with text to be parsed. These object are reference-counted and
must always be freed by the allocator. Adding an import to a `SassImportList`
(via `sass_import_list_push` or `sass_import_list_emplace`, which are the same)
transfers the ownership of the import to the list object. Do not delete it
afterwards; the list releases it, and `sass_import_list_shift` returns the
ownership to the caller.

### Imports and source-maps

Source-maps embedded in imports are not automatically parsed out. Ideally we
would want to automatically load associated source-maps for inputs. Currently
LibSass does not make use of any upstream source-maps. The API has been designed
with that case in mind, but implementation is not done yet. Everything still
works, but additional source-maps may end up as superfluous comments.

### Length-aware content ownership

The `sass_make_content_import_copy`, `_take`, and `_borrow` variants accept
an explicit source length. `sass_make_import_copy`, `_take`, and `_borrow`
accept separate source and source-map lengths. These create terminated internal
copies eagerly: copy and borrow retain caller ownership and need the input only
until the call returns; take releases each transferred input before returning
success. Source and map in a take call must be distinct allocations. A NULL
source/map with zero length retains the legacy meaning of absence, whereas a
non-NULL zero-length source/map is present and empty. The content-import NULL
input instead means empty content. `sass_import_set_error_message_copy`,
`_take`, and `_borrow` similarly copy immediately; NULL/zero clears the error.

These functions return `SassContentStatus`: nonzero length with NULL is invalid,
embedded NUL returns `SASS_CONTENT_EMBEDDED_NUL` rather than truncating, and
failures retain the caller's buffers. On successful take, the `SassBuffer`
callback is called once per non-NULL input (or `sass_free_memory` is used when
it is NULL). Callback/cookie must remain valid until release; callbacks must not
throw. Paths are copied. Legacy `sass_make_import` still takes its two distinct
LibSass-allocated buffers even if creation fails, and
`sass_make_content_import` still copies its NUL-terminated input. Upstream
source maps are stored but not consumed by compilation.

### Basic Usage

```C
#include <sass/import.h>
```

### Sass Import API

```C
/////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////

// Create import entry by reading from `stdin`.
struct SassImport* sass_make_stdin_import(const char* imp_path);

// Create import entry to load the passed input path.
struct SassImport* sass_make_file_import(const char* imp_path);

// Create import entry for the passed data with optional path.
// Note: the `content` is copied; the caller keeps ownership of the
// passed memory (string literals and borrowed buffers are fine).
struct SassImport* sass_make_content_import(const char* content, const char* imp_path);

// Create single import entry returned by the custom importer inside the list.
// Note: source/srcmap can be empty to let LibSass do the file resolving.
// Note: we take ownership of the passed `source` and `srcmap` memory.
struct SassImport* sass_make_import(const char* imp_path, const char* abs_base,
  char* source, char* srcmap, enum SassImportSyntax format);

// Just in case we have some stray import structs
void sass_delete_import(struct SassImport* import);

/////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////

// Getter for specific import format for the given import (force css/sass/scss or set to auto)
enum SassImportSyntax sass_import_get_type(const struct SassImport* import);

// Setter for specific import format for the given import (force css/sass/scss or set to auto)
void sass_import_set_syntax(struct SassImport* import, enum SassImportSyntax syntax);

// Getter for original import path (as seen when parsed)
const char* sass_import_get_imp_path(const struct SassImport* import);

// Getter for resolve absolute path (after being resolved)
const char* sass_import_get_abs_path(const struct SassImport* import);

// Getter for import error message (used by custom importers).
// If error is not `nullptr`, the import must be considered as failed.
const char* sass_import_get_error_message(struct SassImport* import);

// Setter for import error message (used by custom importers).
// If error is not `nullptr`, the import must be considered as failed.
void sass_import_set_error_message(struct SassImport* import, const char* msg);

/////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////

// Create new list container for imports.
struct SassImportList* sass_make_import_list();

// Release memory of list container and all children.
void sass_delete_import_list(struct SassImportList* list);

/////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////

// Return number of items currently in the list.
size_t sass_import_list_size(struct SassImportList* list);

// Remove and return first item in the list (as in a fifo queue).
struct SassImport* sass_import_list_shift(struct SassImportList* list);

// Append an additional import to the list container and take ownership of the import.
void sass_import_list_push(struct SassImportList* list, struct SassImport* import);

// Same as `sass_import_list_push` (kept for API compatibility).
void sass_import_list_emplace(struct SassImportList* list, struct SassImport* import);

/////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////
```
