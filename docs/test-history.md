# Selected test investigations

These are dated investigation results, not current coverage or compatibility
claims. For current runs and scope, see [Developing and testing](developing.md).

## Windows diagnostics, December 2026

On 2026-12-03, the VFS spec runner exercised 15,341 cases with 24 workers using
LibSass's spec checkout at `1b1e2ed2`: 15,218 passed and 123 differed in complete
diagnostics (115 errors and eight warnings). No CSS differences were reported.
These were failures, not skips; canonical expectations were unchanged.

On 2026-12-04, builtin argument validation was moved before global deprecation
warnings and rectangular-space hue errors were aligned with Dart Sass. Remaining
complete-diagnostic differences were captured in LibSass-specific expectations,
without changing canonical expectations. Spec checkout `59f07647f` included three
additional nested-import regressions. All 15,344 cases passed with zero failures,
skips, unsupported cases, or todos, using 24 workers and `SASS_HASH_SEED=12345`.
All 123 originally failing cases had matching complete LibSass stderr, and all 115
primary errors matched canonical and Dart controls. The native aggregate completed
90 suites (89 passing, one explicit allocator skip); MSVC built successfully, and
51 Perl HRX/ownership/plugin checks passed. These Windows results do not establish
POSIX runtime or full Dart-suite success.

## Nested-import worker crashes

A separate Windows MinGW reproduction on 2026-12-03 copied
`directives/import/nested_functions_coverage.hrx` 96 times and ran 24 workers.
Three runs using pre-VFS LibSass `4e4eaca0` had 18, 19, and 21 worker access
violations; three VFS runs had 17, 21, and 24. Debugger traces in both reached
`SharedPtr<Callable>::decRefCount` from `EnvRoot::setFunction` during nested
import evaluation. This shows that this crash predates VFS, not that every worker
failure has the same cause.

Fixes `559d6459` and `f8a80bab` on 2026-12-04 corrected dynamic callable slot
allocation and nested frame lifetime. The expanded HRX regression passed 12 seeded
repetitions, and all 112 import cases passed with seed 12345 and 24 workers.
Failed workers are still reported, and completed results are flushed before the
next case.
