/* SPDX-License-Identifier: MIT */
#ifndef SASS_HRX_H
#define SASS_HRX_H

#include <sass/base.h>

#ifdef __cplusplus
extern "C" {
#endif

/* HRX is a UTF-8 text archive: https://github.com/google/hrx.
 * Parsing never accesses the filesystem. Input is copied and may contain NUL
 * bytes in file contents. Paths are validated according to the HRX grammar,
 * not according to the potentially stricter rules of any host filesystem.
 */
struct SassHrx;

enum SassHrxStatus {
  SASS_HRX_OK = 0,
  SASS_HRX_INVALID_ARGUMENT,
  SASS_HRX_INVALID_UTF8,
  SASS_HRX_INVALID_ARCHIVE,
  SASS_HRX_OUT_OF_MEMORY,
  SASS_HRX_INTERNAL_ERROR
};

/* On success, *archive is owned by the caller and must be released with
 * sass_hrx_delete. On failure it is NULL; *error_offset, if supplied, is the
 * byte offset associated with the error (or zero for non-syntax errors).
 * data may be NULL only if length is zero. Empty archives are valid.
 * Duplicate paths are recorded as warnings and the last entry wins. File
 * ancestor conflicts remain errors. Callers should report the warnings.
 */
ADDAPI enum SassHrxStatus ADDCALL sass_hrx_parse(const char* data, size_t length,
  struct SassHrx** archive, size_t* error_offset);
/* Explicit content ownership alternatives. All parse eagerly and retain no
 * input pointer: copy and borrow retain caller ownership and require bytes to
 * remain valid only until the call returns. take transfers only on SASS_HRX_OK,
 * and releases non-NULL bytes before returning success; on failure the caller
 * retains them. The callback and cookie follow SassBuffer's contract. These
 * operations may copy internally and accept embedded NUL and non-terminated
 * input just like sass_hrx_parse. */
/* Parse caller-owned bytes. */
ADDAPI enum SassHrxStatus ADDCALL sass_hrx_parse_copy(const char* data, size_t length,
  struct SassHrx** archive, size_t* error_offset);
/* Parse borrowed bytes without modifying them. */
ADDAPI enum SassHrxStatus ADDCALL sass_hrx_parse_borrow(const char* data, size_t length,
  struct SassHrx** archive, size_t* error_offset);
/* Parse and release transferred bytes on success. */
ADDAPI enum SassHrxStatus ADDCALL sass_hrx_parse_take(struct SassBuffer buffer,
  struct SassHrx** archive, size_t* error_offset);
/* Release the owned object. */
ADDAPI void ADDCALL sass_hrx_delete(struct SassHrx* archive);
/* Return a static description of the status. */
ADDAPI const char* ADDCALL sass_hrx_get_status_message(enum SassHrxStatus status);

/* Parse warnings, one per duplicate occurrence. Paths are borrowed until the
 * archive is deleted; offsets point to the duplicate path in the input.
 * Invalid indexes return NULL for path and zero for offset.
 */
/* Return the number of duplicate-path warnings. */
ADDAPI size_t ADDCALL sass_hrx_get_warning_count(const struct SassHrx* archive);
/* Return the borrowed path of a duplicate warning. */
ADDAPI const char* ADDCALL sass_hrx_get_warning_path(const struct SassHrx* archive, size_t index);
/* Return the input byte offset of a duplicate warning. */
ADDAPI size_t ADDCALL sass_hrx_get_warning_offset(const struct SassHrx* archive, size_t index);

/* Append an entry to an archive created by parse. Directory paths have no
 * trailing slash and content must be NULL with length zero. File data may be
 * NULL only for zero length. Strings and bytes are copied. The entire entry
 * must be valid UTF-8 and follow HRX path/uniqueness rules. On failure the
 * archive is unchanged. Existing accessor pointers may be invalidated by a
 * successful append. NULL archive or path is invalid.
 */
ADDAPI enum SassHrxStatus ADDCALL sass_hrx_add(struct SassHrx* archive,
  const char* path, bool directory, const char* content, size_t length);

/* Explicit entry content ownership alternatives. Content is eagerly copied;
 * copy and borrow require the input only until the call returns. take releases
 * non-NULL bytes on SASS_HRX_OK before returning; failure retains caller
 * ownership. Directory input must be NULL and length zero. The path is copied
 * and is not subject to content ownership. */
/* Append copied caller-owned content. */
ADDAPI enum SassHrxStatus ADDCALL sass_hrx_add_copy(struct SassHrx* archive,
  const char* path, bool directory, const char* content, size_t length);
/* Append borrowed content without modifying it. */
ADDAPI enum SassHrxStatus ADDCALL sass_hrx_add_borrow(struct SassHrx* archive,
  const char* path, bool directory, const char* content, size_t length);
/* Append and release transferred content on success. */
ADDAPI enum SassHrxStatus ADDCALL sass_hrx_add_take(struct SassHrx* archive,
  const char* path, bool directory, struct SassBuffer content);

/* Serialize entries, choosing a boundary that cannot conflict with contents.
 * Comments are not retained. The allocated buffer is NUL-terminated but may
 * contain embedded NUL; use *length. Free it with sass_free_memory. On error
 * *data is NULL and *length is zero. Both output pointers are required.
 */
ADDAPI enum SassHrxStatus ADDCALL sass_hrx_serialize(const struct SassHrx* archive,
  char** data, size_t* length);

/* Accessors return borrowed data valid until a successful append or deletion.
 * Invalid indexes return NULL (or zero/false). File content has an explicit
 * byte length and a trailing NUL for convenience; it need not be NUL-free.
 * Directory names omit the trailing slash. Comments are not entries.
 */
/* Return the number of archive entries. */
ADDAPI size_t ADDCALL sass_hrx_get_count(const struct SassHrx* archive);
/* Return the borrowed path of an entry. */
ADDAPI const char* ADDCALL sass_hrx_get_path(const struct SassHrx* archive, size_t index);
/* Return whether an entry is a directory. */
ADDAPI bool ADDCALL sass_hrx_get_is_directory(const struct SassHrx* archive, size_t index);
/* Return borrowed file bytes and their length. */
ADDAPI const char* ADDCALL sass_hrx_get_content(const struct SassHrx* archive, size_t index, size_t* length);

#ifdef __cplusplus
}
#endif
#endif
