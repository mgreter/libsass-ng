# Compiler API

A `SassCompiler` owns a compilation's settings, state, results and diagnostics.
Create a new compiler for each compilation and configure it before parsing.
Include `<sass.h>` or `<sass/compiler.h>` with the other headers you use.

1. Create a compiler with `sass_make_compiler()` and check for NULL.
2. Set options and attach one [entry import](api-import.md). The compiler
   retains its own reference; release the caller's reference.
3. Call `sass_compiler_parse`, `sass_compiler_compile`, and
   `sass_compiler_render` in order, checking `sass_compiler_get_status` after
   each phase. On failure inspect the error and discard the compiler.
4. Copy or consume the CSS, source map and diagnostics while their owner is
   alive. Release the compiler with `sass_delete_compiler`.

The [complete example](api-compiler-example.md) compiles in-memory text and
handles errors without writing files. `sass_compiler_execute(compiler)` is an
alternative that runs the phases and writes output and source maps according to
configuration. Its return value includes write failures. It may write an error
stylesheet on compilation failure when an output file is configured.

## Configuration

- Use `sass_compiler_set_output_style` for `SASS_STYLE_NESTED`,
  `SASS_STYLE_EXPANDED`, `SASS_STYLE_COMPACT` or `SASS_STYLE_COMPRESSED`.
- `sass_compiler_set_precision` controls numeric output precision; values are
  clamped to 0–100, with a default of 10.
- `sass_compiler_add_include_paths` accepts paths separated by `:` on Unix or
  `;` on Windows. Set a working directory with `sass_compiler_set_work_directory`
  where needed. Imports may also be supplied by [custom importers](api-importer.md)
  or a [virtual filesystem](api-vfs.md).
- `sass_compiler_set_input_syntax` controls an AUTO entry point. An explicit
  syntax on the import takes precedence; file extensions are used for AUTO.
- Color, Unicode, terminal width detection and stderr suppression are
  configurable through the logger functions in `sass/compiler.h`.

## Output and source maps

After a successful render, get CSS with `sass_compiler_get_output_string`.
Empty output may be represented by an empty or NULL string. If a source map
mode is enabled, inspect `sass_compiler_get_srcmap_string` and
`sass_compiler_get_footer_string`; append the footer to the CSS when present.
Choose `SASS_SRCMAP_CREATE` for a separate map without a CSS footer,
`SASS_SRCMAP_EMBED_LINK` for a link, or `SASS_SRCMAP_EMBED_JSON` to embed it.
Set output and source-map paths before rendering when producing a map. The
separate phase functions return the data in memory; use the write functions or
write the returned data yourself. Keep the compiler alive while using borrowed
result pointers.

`sass_compiler_get_included_files_count` and
`sass_compiler_get_included_file_path` provide the included-file inventory.
`sass_compiler_find_include` returns an allocated path which must be freed with
`sass_free_c_string`; NULL means no match. See the public header for all
options and accessor signatures.
