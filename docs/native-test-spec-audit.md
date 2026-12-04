# Native test and Sass spec placement audit

Recorded 2026-12-04. This was a targeted sample of 14 native test files, not a
complete suite inventory. The authoritative spec checkout was reviewed at
`883a46a63`. Its contribution policy prohibits LLM-written or modified code
and prose; do not submit generated fixtures to that repository.

## Confirmed overlaps

- `test/test_builtin_reachability.cpp` checks `color.to-space(lch(50% none
  none), lab)` and `color.to-space(oklch(50% none none), oklab)`. Both
  expressions and corresponding values also occur in
  `spec/libsass/regressions/color_missing_channels.hrx`, under `analogous/lab_lch`.
- `test/test_color_followups.cpp` checks negative chroma in `color.change`.
  The same expression and value occur in
  `spec/core_functions/color/change/lch.hrx`, under `chroma/negative`.

These are overlapping language results, not proof that native and spec runs
exercise the same API and diagnostics or that either test is redundant in all
configurations. No tests were removed. The native color follow-up also checks
other color operations, output modes and a CSS roundtrip.

## Further candidates

Review the language-facing cases in `test_builtin_function_edges.cpp`,
`test_parser_public_reachability.c`, `test_parser_eval_reachability.c`,
`test_selector_followups.cpp`, `test_eval_995.cpp`, and
`test_module_comment_imports.cpp` against the active spec checkout. Similar
inputs alone are not sufficient to justify deleting native coverage. Preserve
entry-point syntax, exact EOF and CRLF bytes, multi-file inputs, full output and
warnings, as well as native status and diagnostic-field assertions.

Keep tests native when they exercise API ownership, callbacks, allocation
failures, platform behavior, internal invariants or compiler configuration.
Before any migration, establish runner discovery and compare both LibSass and
Dart Sass, including complete stderr. A normal runner pass alone does not prove
complete diagnostic equality. The broader suite still needs review.
