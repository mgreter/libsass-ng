# Diagnostics and traces

Check `sass_compiler_get_status` after each compilation phase. Zero indicates
success; nonzero indicates failure. On failure, `sass_compiler_get_error`
provides a compiler-owned `SassError`. `sass_error_get_string` returns the plain
message, while `sass_error_get_formatted` includes presentation and may contain
colors or Unicode depending on logger settings. Error line and column getters
are one-based; path and content may be useful for an editor or build tool.

`sass_compiler_get_warn_string` returns warnings independently of the error
status, including warnings preceding an error. It returns NULL if there are no
warnings. Its borrowed string is valid until the next compiler phase or deletion;
copy it if it must persist. Disable automatic stderr output with
`sass_compiler_set_suppress_stderr(compiler, true)` when displaying diagnostics
in the host.

```c
const char *warnings = sass_compiler_get_warn_string(compiler);
if (warnings) fputs(warnings, stderr);
if (sass_compiler_get_status(compiler)) {
  const struct SassError *error = sass_compiler_get_error(compiler);
  const char *text = error ? sass_error_get_formatted(error) : NULL;
  fputs(text ? text : "Compilation failed\n", stderr);
}
```

This fragment assumes an existing compiler and `<stdio.h>`/`<sass.h>`. See the
[complete compilation example](api-compiler-example.md). The error belongs to
the compiler; do not delete it. `sass_error_get_css` and `sass_error_get_json`
return allocated strings; release them with `sass_free_c_string`.

## Traces

Use `sass_error_count_traces` and `sass_error_get_trace` to inspect error stack
traces. Trace, span, source and string getters expose borrowed data; do not keep
it beyond the lifetime of the owning error/compiler. The error trace API returns
`const SassTrace *`, while the trace accessors currently take non-const pointers;
C clients that inspect a trace must explicitly cast for those accessors, without
modifying or freeing the object. Source positions have both zero-based (`_ln`,
`_col`) and one-based (`_line`, `_column`) accessors. See
[`sass/traces.h`](../include/sass/traces.h) for the complete signatures.
