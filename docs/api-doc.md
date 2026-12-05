# C API overview

Include `<sass.h>` and link against LibSass. Applications can use C; building
LibSass itself requires a C++ toolchain and its runtime. The public headers use
opaque handles, so applications should use the accessor functions rather than
relying on internal representation.

A typical compilation creates a `SassCompiler`, sets options and an entry
`SassImport`, calls parse, compile and render, inspects status, and consumes the
output before deleting the compiler. See the [complete example](api-compiler-example.md).
Each failed compilation is terminal: create a new compiler for a retry.

## Ownership and errors

- Delete owned compiler and import handles with `sass_delete_compiler` and
  `sass_delete_import`. Setting an entry point retains an import reference, so
  release the caller's reference after setting it.
- Registering a custom function, importer or header transfers that object to
  the compiler. Callback cookies are application-owned; keep them alive as
  long as the callback can run.
- Treat pointers from result and diagnostic getters as borrowed unless their
  declarations say otherwise. Copy data that must outlive its owner or the
  operation that updates it. Free owned strings returned by APIs such as
  `sass_error_get_json` with `sass_free_c_string`.
- Content APIs distinguish `copy`, `borrow`, and `take`; see
  [content ownership](api-content.md) and each API's contract. A failed `take`
  call leaves ownership with the caller.
- Handles must not be NULL unless the API explicitly allows it. Check
  allocations, content statuses and compilation status; do not pass an invalid
  handle to a LibSass function.

Set `sass_compiler_set_suppress_stderr(compiler, true)` when the host wants to
present diagnostics itself. `sass_compiler_get_warn_string` and
`sass_compiler_get_error` provide warnings and errors separately; see
[diagnostics](api-error.md).

## API guides

[Compiler](api-compiler.md) | [Imports](api-import.md) |
[Functions](api-function.md) | [Importers](api-importer.md) |
[Values](api-value.md) | [Variables](api-variable.md) |
[Virtual filesystem](api-vfs.md) | [HRX](api-hrx.md)
