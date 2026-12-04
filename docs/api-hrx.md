## HRX archives

The optional native spec runner (`bin/test-specs`, or `bin\test-specs.exe`
on Windows) uses this public API. See the [native runner guide](../Readme.md#native-sass-spec-runner).

`sass_hrx_parse_copy` parses a UTF-8 [HRX](https://github.com/google/hrx) archive
from a byte buffer without touching the filesystem. Check its status and byte
error offset before accessing the returned handle. The archive owns the paths
and contents returned by the indexed accessors; content lengths are explicit
and may include NUL bytes. Directories are separate entries, and comments are
not returned. Duplicate paths in parsed archives produce one warning per repeat;
the last entry wins. Query `sass_hrx_get_warning_count`, `sass_hrx_get_warning_path`,
and `sass_hrx_get_warning_offset` and report these warnings to users. File/ancestor
conflicts remain errors. The warning path is borrowed until archive deletion.
`sass_hrx_add_copy` still rejects duplicate paths. Release the handle with
`sass_hrx_delete`. Create an empty handle by parsing an empty input, add validated
entries with `sass_hrx_add_copy`, and write an archive with `sass_hrx_serialize`.
Serialization chooses a collision-free
boundary and preserves file bytes, but does not preserve comments. Release the
serialized buffer with `sass_free_memory`.

Revisit HRX style normalization later, first considering the Sass spec's Dart
linting and formatting tools. The native experiment is preserved on the
`archive/hrx-normalization` branch. Fixture bytes, including missing final
newlines, can affect Sass diagnostics and must not be changed indiscriminately.

### Content ownership

| API | Input ownership | Required lifetime |
| --- | --- | --- |
| `*_copy` | Caller retains input; archive owns its copied data. | Until the call returns. |
| `sass_hrx_parse_borrow`, `sass_hrx_add_borrow` | Caller retains input; it is never mutated or freed. | Until the call returns; parsing and adding are eager and may copy. |
| `sass_hrx_parse_take`, `sass_hrx_add_take` | Transfer occurs only on success. | Non-NULL input is released before successful return; on failure caller retains it. |

A `SassBuffer` supplies bytes, length, optional release callback and cookie. A
NULL callback uses `sass_free_memory`; otherwise the callback is called once with
its cookie and original bytes and length. Callback and cookie must remain valid
until release; callbacks must not throw. NULL data is allowed only with zero
length; directory entries additionally require NULL data. All content APIs
accept non-terminated buffers and embedded NUL, subject to HRX UTF-8 validation.
Paths are copied, not transferred. Archive accessors still return NUL-terminated
owned copies, valid until the next successful append or deletion.

The API does not extract files or apply host-specific filesystem safety rules;
consumers that write entries must also defend against symlinks, existing files
and platform path aliases.


The HRX API has no configurable parsing options: UTF-8 validation, path rules,
and duplicate handling are fixed. There are therefore no option setters or
initialization structure. Indexed getters use `sass_hrx_get_*`; `sass_hrx_add_copy`
is the entry mutation operation. Calls do not access disk. The archive is not
thread-safe; synchronize all concurrent use. C++ exceptions do not cross the C
API boundary. See [the header](../include/sass/hrx.h) for exact signatures.

### Example

```C
struct SassHrx* archive = NULL;
size_t offset = 0;
enum SassHrxStatus status = sass_hrx_parse_copy(data, length, &archive, &offset);
if (status != SASS_HRX_OK) return 1;
for (size_t i = 0; i < sass_hrx_get_warning_count(archive); ++i)
  fprintf(stderr, "Duplicate %s at byte %zu\n",
          sass_hrx_get_warning_path(archive, i),
          sass_hrx_get_warning_offset(archive, i));
for (size_t i = 0; i < sass_hrx_get_count(archive); ++i) {
  size_t size = 0;
  const char* content = sass_hrx_get_content(archive, i, &size);
  /* Inspect sass_hrx_get_path(archive, i), content and size here. */
  (void)content;
}
sass_hrx_delete(archive);
```

### Normalizing archives with `hrx-util`

Build with `gmake -j32 hrx-util`. The normalizer requires an explicit output
mode and scope:

```text
hrx-util normalize --stdout --scope specs input.hrx > normalized.hrx
hrx-util normalize --check --scope specs input.hrx
hrx-util normalize --stdout --scope layout input.hrx > normalized.hrx
```

Write to a **different** file: shell redirection to the input file truncates it
before the utility reads it. `--check` writes nothing and returns 0 if the
archive is already normalized, 1 if it differs or cannot be normalized, and 2
for invalid invocation. `--stdout` returns 1 on input or output errors.

Both scopes preserve every file's exact bytes, including missing or multiple
trailing newlines, CRLFs, NULs, and Sass variables. Neither edits Sass or
expectations. `layout` preserves entry order and explicit directories while
canonicalizing headers and choosing a safe boundary. It refuses all comments.
`specs` preserves first-seen sibling order and stably orders test-directory files
by category (options, input, other files and subdirectories, output, warning,
error), with default expectations before implementation-specific ones. It adds
80-equals dividers between sections and removes only a complete divider between
two named entries; it refuses other HRX comments and explicit directory entries.
Both scopes refuse duplicate paths and report each duplicate's byte offset
instead of silently collapsing them. Malformed or non-UTF-8 archives
also fail; the current HRX parser rejects CRLF headers, although CRLF file
contents are preserved.

This is not a byte-for-byte clone of the sass-spec TypeScript serializer: that
serializer sorts implementation-specific output, warning, and error names and
uses a fixed `<===>` boundary. The normalizer preserves first-seen order within
categories and uses a collision-free boundary. It also retains names the
serializer's filename filters may omit.
Neither scope infers whether a missing trailing newline is intentional, renames
tests, changes variable names, or implements all style-guide recommendations.

Run `python test/test_hrx_util.py` after building. For the optional broad
cross-check, set `SASS_SPEC_DIR` to a sass-spec checkout with Node and its
existing dependencies installed, then run `python test/test_hrx_serializer.py`.
It reads that checkout without writing to it and requires `g++` and `lib/libsass.a`.
