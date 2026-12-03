/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#ifndef SASS_C_IMPORT_H
#define SASS_C_IMPORT_H

#include <sass/base.h>

#ifdef __cplusplus
extern "C" {
#endif

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Create import entry by reading from `stdin`.
  ADDAPI struct SassImport* ADDCALL sass_make_stdin_import(const char* imp_path);

  // Create import entry to load the passed input path.
  ADDAPI struct SassImport* ADDCALL sass_make_file_import(const char* imp_path);

  // Create import entry for the passed data with optional path.
  // Note: the `content` is copied; the caller keeps ownership of the
  // passed memory (string literals and borrowed buffers are fine).
  ADDAPI struct SassImport* ADDCALL sass_make_content_import(const char* content, const char* imp_path);

  // Create single import entry returned by the custom importer inside the list.
  // Note: source/srcmap can be empty to let LibSass do the file resolving.
  // The function takes ownership of distinct source/srcmap buffers allocated with
  // sass_alloc_memory, including when it returns NULL.
  ADDAPI struct SassImport* ADDCALL sass_make_import(const char* imp_path, const char* abs_base,
    char* source, char* srcmap, enum SassImportSyntax format);

  // Length-aware alternatives. Paths are copied; source and source-map bytes
  // are copied into terminated storage before return. No payload may contain
  // NUL. NULL with zero length means absent source/source-map for make_import,
  // and empty content for make_content_import. NULL output or NULL bytes with
  // nonzero length is invalid. On failure *out is NULL when out is non-NULL.
  // copy and borrow retain caller ownership and need input only through the
  // call. take transfers on success only and releases each non-NULL input
  // before returning; source and source-map pointers must be distinct.
  // Copy content as described above.
  ADDAPI enum SassContentStatus ADDCALL sass_make_content_import_copy(
    const char* content, size_t length, const char* path, struct SassImport** out);
  // Borrow content as described above.
  ADDAPI enum SassContentStatus ADDCALL sass_make_content_import_borrow(
    const char* content, size_t length, const char* path, struct SassImport** out);
  // Take content as described above.
  ADDAPI enum SassContentStatus ADDCALL sass_make_content_import_take(
    struct SassBuffer content, const char* path, struct SassImport** out);
  // Copy content as described above.
  ADDAPI enum SassContentStatus ADDCALL sass_make_import_copy(const char* imp_path, const char* abs_path,
    const char* source, size_t source_length, const char* srcmap, size_t srcmap_length,
    enum SassImportSyntax format, struct SassImport** out);
  // Borrow content as described above.
  ADDAPI enum SassContentStatus ADDCALL sass_make_import_borrow(const char* imp_path, const char* abs_path,
    const char* source, size_t source_length, const char* srcmap, size_t srcmap_length,
    enum SassImportSyntax format, struct SassImport** out);
  // Take content as described above.
  ADDAPI enum SassContentStatus ADDCALL sass_make_import_take(const char* imp_path, const char* abs_path,
    struct SassBuffer source, struct SassBuffer srcmap, enum SassImportSyntax format, struct SassImport** out);

  // Just in case we have some stray import structs
  ADDAPI void ADDCALL sass_delete_import(struct SassImport* import);

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Getter for specific import format for the given import (force css/sass/scss or set to auto)
  ADDAPI enum SassImportSyntax ADDCALL sass_import_get_type(const struct SassImport* import);

  // Setter for specific import format for the given import (force css/sass/scss or set to auto)
  ADDAPI void ADDCALL sass_import_set_syntax(struct SassImport* import, enum SassImportSyntax syntax);

  // Getter for original import path (as seen when parsed)
  ADDAPI const char* ADDCALL sass_import_get_imp_path(const struct SassImport* import);

  // Getter for resolve absolute path (after being resolved)
  ADDAPI const char* ADDCALL sass_import_get_abs_path(const struct SassImport* import);

  // Getter for import error message (used by custom importers).
  // If error is not `nullptr`, the import must be considered as failed.
  ADDAPI const char* ADDCALL sass_import_get_error_message(struct SassImport* import);

  // Setter for import error message (used by custom importers).
  // If error is not `nullptr`, the import must be considered as failed.
  ADDAPI void ADDCALL sass_import_set_error_message(struct SassImport* import, const char* msg);

  // Set a length-aware error message. NULL and length zero clears the message;
  // non-NULL empty input sets an empty message. Embedded NUL is rejected.
  // copy/borrow retain the input through return; take releases on success only.
  // Copy content as described above.
  ADDAPI enum SassContentStatus ADDCALL sass_import_set_error_message_copy(struct SassImport* import, const char* msg, size_t length);
  // Borrow content as described above.
  ADDAPI enum SassContentStatus ADDCALL sass_import_set_error_message_borrow(struct SassImport* import, const char* msg, size_t length);
  // Take content as described above.
  ADDAPI enum SassContentStatus ADDCALL sass_import_set_error_message_take(struct SassImport* import, struct SassBuffer msg);

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Create new list container for imports.
  ADDAPI struct SassImportList* ADDCALL sass_make_import_list(void);

  // Release memory of list container and all children.
  ADDAPI void ADDCALL sass_delete_import_list(struct SassImportList* list);

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Return number of items currently in the list.
  ADDAPI size_t ADDCALL sass_import_list_size(struct SassImportList* list);

  // Remove and return first item in the list (as in a fifo queue).
  ADDAPI struct SassImport* ADDCALL sass_import_list_shift(struct SassImportList* list);

  // Append additional import to the list container and take ownership of the import.
  // Do not delete the import afterwards; the list releases it when deleted, and
  // `sass_import_list_shift` hands the ownership back to the caller.
  ADDAPI void ADDCALL sass_import_list_push(struct SassImportList* list, struct SassImport* import);

  // Same as `sass_import_list_push` (kept for API compatibility).
  ADDAPI void ADDCALL sass_import_list_emplace(struct SassImportList* list, struct SassImport* import);

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

#ifdef __cplusplus
} // __cplusplus defined.
#endif

#endif
