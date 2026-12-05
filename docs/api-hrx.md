# HRX archives

The public HRX API (`<sass/hrx.h>`, also included by `<sass.h>`) parses and constructs [HRX](https://github.com/google/hrx) archives entirely in memory. Parsing does not access the filesystem or extract files. An archive owns its copied paths and file contents; use explicit lengths when handling content because it can contain NUL bytes.

## Parse an archive

Use `sass_hrx_parse_copy()`, `sass_hrx_parse_borrow()`, or `sass_hrx_parse_take()` to parse a byte buffer. An empty input is a valid empty archive. The archive data is parsed eagerly and no input pointer is retained. Check the returned `SassHrxStatus` before using the handle, and release a successful handle with `sass_hrx_delete()`.

| API | Input ownership | Required input lifetime |
| --- | --- | --- |
| `sass_hrx_parse_copy(data, length, ...)` | Caller retains the bytes; parsing copies data. | Through the call. |
| `sass_hrx_parse_borrow(data, length, ...)` | Caller retains the bytes; parsing does not modify them and copies eagerly. | Through the call. |
| `sass_hrx_parse_take(buffer, ...)` | Ownership transfers only on `SASS_HRX_OK`; the input is released before successful return. | On failure, caller retains the bytes and their release responsibility. |

A taken `SassBuffer` is released once through its `release` callback, which receives the original pointer, length, and cookie, or with `sass_free_memory()` if the callback is NULL. The callback and cookie must remain valid until release. A NULL data pointer is valid only for zero length. Input need not be NUL-terminated; embedded NUL is supported in file content. The archive format is UTF-8 text, so invalid UTF-8 is rejected with `SASS_HRX_INVALID_UTF8`; `error_offset`, when supplied, identifies the offending byte. For other syntax errors, the offset identifies the relevant byte where available. Non-syntax failures may report offset zero.

The parser records duplicate paths as warnings: the last occurrence wins, and there is one warning for each duplicate occurrence. Use `sass_hrx_get_warning_count()`, `sass_hrx_get_warning_path()`, and `sass_hrx_get_warning_offset()` to report them. Warning paths are borrowed and remain valid until archive deletion; offsets are byte offsets in the original input. A path that conflicts with a file ancestor is an archive error, not a duplicate warning.

The parser applies the HRX grammar's path rules, not the potentially stricter rules of the host filesystem. Successful parsing does not imply that paths are safe to write to disk.

## Inspect, add, and serialize entries

Use `sass_hrx_get_count()` and the indexed accessors to inspect entries. Comments are not entries. `sass_hrx_get_path()` returns the path; directory paths omit the trailing slash. `sass_hrx_get_is_directory()` distinguishes directories from files. `sass_hrx_get_content()` returns borrowed file bytes and their exact length, with a trailing NUL for convenience; content may also contain NUL bytes, so use the length. Directory content is absent. Returned strings/content remain valid until a successful append or archive deletion. A successful append can invalidate all existing accessor pointers.

Create an empty archive by parsing an empty input, then append entries with `sass_hrx_add_copy()`, `sass_hrx_add_borrow()`, or `sass_hrx_add_take()`. All three eagerly copy the path and content, so copy and borrow inputs are required only until the call returns; borrow never modifies the caller's bytes. Take transfers and releases non-NULL content only on `SASS_HRX_OK`; on failure the caller retains it. Directory entries require NULL content and zero length. File content may be NULL only when its length is zero. Paths and file data must satisfy HRX path and UTF-8 rules. Duplicate additions and file/ancestor conflicts fail, leaving the archive unchanged.

`sass_hrx_serialize()` writes the entries as HRX text, selecting a boundary that does not conflict with file contents. Comments and original formatting are not preserved. On success, the output is allocated, NUL-terminated for convenience, and may contain embedded NUL; use the returned length and release it with `sass_free_memory()`. On failure, the output data is NULL and its length is zero. Both output pointers are required.

There are no configurable parser options: UTF-8 validation, path rules, and duplicate handling are fixed. The archive API performs no filesystem access and is not thread-safe; synchronize concurrent access. C++ exceptions do not cross the C API boundary. See [`hrx.h`](../include/sass/hrx.h) for status values and exact signatures.

## Example: parse, report warnings, and inspect

```c
#include <sass.h>
#include <stdio.h>

int inspect_hrx(const char* data, size_t length) {
  struct SassHrx* archive = NULL;
  size_t error_offset = 0;
  enum SassHrxStatus status =
      sass_hrx_parse_copy(data, length, &archive, &error_offset);
  if (status != SASS_HRX_OK) {
    fprintf(stderr, "Invalid HRX at byte %zu: %s\n", error_offset,
            sass_hrx_get_status_message(status));
    return 1;
  }

  for (size_t i = 0; i < sass_hrx_get_warning_count(archive); ++i) {
    fprintf(stderr, "Duplicate path %s at byte %zu\n",
            sass_hrx_get_warning_path(archive, i),
            sass_hrx_get_warning_offset(archive, i));
  }

  for (size_t i = 0; i < sass_hrx_get_count(archive); ++i) {
    const char* path = sass_hrx_get_path(archive, i);
    if (sass_hrx_get_is_directory(archive, i)) {
      printf("directory: %s\n", path);
    } else {
      size_t content_length = 0;
      const char* content =
          sass_hrx_get_content(archive, i, &content_length);
      printf("file: %s (%zu bytes)\n", path, content_length);
      /* Consume content_length bytes; content may contain NUL. */
      (void)content;
    }
  }

  sass_hrx_delete(archive);
  return 0;
}
```

## Safety when extracting

HRX parsing is not an extraction API and does not prevent filesystem hazards. Before writing entries, apply the destination platform's stricter rules: reject absolute paths, traversal and aliases that escape the chosen root; account for case folding, reserved names, separators, and normalization differences; and defend against symlinks, existing files, and races between validation and creation. Use filesystem operations that keep writes rooted in the intended destination rather than trusting archive paths directly.
