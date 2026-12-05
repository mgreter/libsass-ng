# Content ownership

Length-aware content APIs specify who owns the input bytes. Check the return
status before using the output or assuming that a transfer occurred.

| Mode | Caller responsibility |
| --- | --- |
| `copy` | Retain and release the original bytes; the API makes its own copy. |
| `borrow` | Retain the bytes without modifying them for the documented lifetime. Import, value and HRX operations consume them eagerly; VFS registrations may retain them. |
| `take` | On success, the API takes responsibility for the buffer; on failure the caller retains it. |

A `SassBuffer` contains a pointer, byte length, release callback and cookie. A
NULL release callback selects `sass_free_memory`; otherwise the callback is
called with the original pointer and length. Keep the callback and cookie valid
until release, and do not throw from a callback. The relevant header specifies
when release occurs and whether empty or embedded-NUL inputs are accepted.

- [Imports](api-import.md) and [values](api-value.md) copy into terminated
  storage and reject embedded NUL.
- [HRX](api-hrx.md) accepts explicit lengths subject to archive UTF-8 rules.
- [VFS](api-vfs.md) can retain borrowed buffers, pin views and reload evicted
  data. Loader results have their own ownership rules: owned loader output can
  transfer even when loading fails. Read that guide before using loaders.

For LibSass-allocated memory, use `sass_free_memory` or the documented specific
free function, rather than assuming that the host and library use the same
allocator. Borrowed result strings and handles must not be freed by the caller.
