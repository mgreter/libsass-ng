# Full-suite line coverage

Measured on **2026-12-03** from a clean production build and committed test snapshots.

**23,407 / 23,706 executable C++ source lines covered: 98.74%.**
There are **299 uncovered lines**. The requested **99% was not reached**:
with this denominator, another **62 lines** must execute to reach it.
No historical coverage counters or exploratory probe runs were merged.

The preceding clean full-suite measurement was **23,303 / 23,749 (98.12%)**,
with 446 missing lines. Parallel implementation and test-only passes cover
**118 previously missed, unchanged source lines**, with **no coverage lost on
mapped, still-executable lines**. The executable denominator decreased by 43
following proven unreachable helper/branch cleanup; these are not 43 additional
test hits.

## Build and provenance

| Component | Revision |
| --- | --- |
| LibSass production source | `4e044053b511515fc2fd2fda2ad6ee17a4b54930` |
| LibSass GCC coverage tests | `464cc98e45d5cf8e2ca56996ca06b8cd088eb0d2` |
| LibSass final MSVC tests | `f64bc73a4894b4e3c8e3016abd52781f33511961` |
| SassC | `e341e38f3d9f0f27e0a47f2521c326f918a3edad` |
| Sass spec | `1b1e2ed2c7ce69045904eee011b6674d621b6a03` |

- Windows x64, Strawberry GCC 13.2.0, static C++11 build.
- Production compilation used `--coverage -O0 -g`; the final optimization flag
  was `-O0`. Linking used `--coverage`.
- All production objects and original coverage notes were built from scratch.
  Production source and headers were then frozen while parallel test-only passes
  continued. The final test snapshot was verified to have identical production
  source and headers before being overlaid into the isolated build.
- Each test workload used a separate fresh `GCOV_PREFIX` with
  `GCOV_PREFIX_STRIP=2`. Test execution within each counter root was serialized.
- Native executables used a 64 MiB Windows stack for the release-queue test.

The local artifact directory is
`D:\cv-99-target-20261203-1301`. It contains the source snapshots,
`revisions.json`, `test-revisions.json` with all 69 test-source hashes, exact
build commands and effective flags, build/test logs, `native-results.json`,
`coverage-report.json`, `coverage-summary.txt`, `coverage-comparison.json`,
`validation-summary.json`, reporting/validation scripts, and matching original
`.gcno` files and fresh `.gcda` counters. The report uses
`native-aggregate-final-counters` and `native-standalone-final-counters`.
The preceding baseline remains in `D:\cv-99-final-20261203`.
Generated artifacts are not committed.

After the coverage snapshot was frozen, MSVC exposed an allocator conversion in
two selector-test local string declarations. A test-only type-inference fix
passed the targeted GCC selector suite and all final MSVC suites. No production
source changed. The coverage snapshot and its hashes were left untouched;
`msvc/result-tests.json` separately records the later committed test revision.

## Tests executed

| Workload | Result |
| --- | --- |
| Complete active LibSass Sass spec suite | 15,341 passed; 0 failures, todos, ignored cases, or errors |
| Standard native `make test` aggregate | 41 passed; 1 skipped; all 42 targets executed |
| Every standalone native test source | 69 attempted: 64 passed, 1 skipped, 4 could not compile |
| SassC standard-stream regressions | 4 passed |
| Unicode working-directory end-to-end fixtures | 2 passed |
| Independent clean MSVC Debug/AddressSanitizer library | All 97 production translation units built; 17 changed/new suites passed |
| Visual Studio solution build | Passed |
| Supplementary old/new parser compatibility | 168 unit/identifier/Unicode-escape cases; identical exit status, stdout and stderr; counters excluded |

The aggregate and standalone runs overlap and must not be added together as
independent test-case counts. The `.c` public C API harnesses were compiled as
C99 and linked against the newly instrumented library; C++ harnesses additionally
exercise callback exceptions and allocator failures around that API.
Standalone library-linked runs also capture production counters for tests whose
normal Makefile recipes compile utility implementations separately.

`test_memory_allocator.cpp` explicitly skips when the custom allocator is
 disabled. Four existing legacy tests could not compile:

| Test | Existing blocker |
| --- | --- |
| `test_hash_mutation.cpp` | Removed `Sass::MemoryPool` API |
| `test_lurlparser.cpp` | Removed `src/memory/shared_ptr.hpp` header |
| `test_offset.cpp` | Removed `src/position.hpp` header |
| `test_source_data.cpp` | Obsolete source classes and interfaces |

All runnable tests passed. This is not a claim that every tracked test compiled;
the four legacy blockers were left unchanged. The spec runner emitted a Node.js
`DEP0190` warning but exited successfully. The comma-decimal numeric-locale test
ran with `German_Germany.1252` in both GCC and MSVC, rather than taking its
explicit unavailable-locale skip.

Six new aggregate suites cover public parser escapes and diagnostics, nested
module configuration, selector extension/media/unification, internal
AST/environment/visitor states, public compiler allocation failure and runtime
validation. The compiler harness sweeps real parse/compile allocation failures,
asserts error status and successful recovery, and checks importer/header
ownership on registration failure. GNU `realloc` wrapping verifies error-JSON
fallback and recovery; this subcase explicitly skips in the MSVC run.

Runtime coverage includes JSON integrity/Unicode errors, CRLF and bare-CR source
positions, quoted scanner errors, relative paths, inactive process-local console
handles, owned sparse-file size limits and invalid plugin filenames. Platform
facilities report explicit skips if unavailable. Existing GNU-wrapped JSON
allocation/ownership sweeps still run against the production library, not a
separately recompiled JSON implementation.

## Largest remaining gaps

Sorted by the number of uncovered executable source lines, not file size.

| Source | Covered / executable | Line coverage | Missing |
| --- | ---: | ---: | ---: |
| [eval.cpp](../src/eval.cpp) | 1,842 / 1,912 | 96.34% | 70 |
| [parser_stylesheet.cpp](../src/parser_stylesheet.cpp) | 2,842 / 2,878 | 98.75% | 36 |
| [inspect.cpp](../src/inspect.cpp) | 1,160 / 1,178 | 98.47% | 18 |
| [ast_sel_weave.cpp](../src/ast_sel_weave.cpp) | 312 / 324 | 96.30% | 12 |
| [environment.cpp](../src/environment.cpp) | 488 / 500 | 97.60% | 12 |
| [extender.cpp](../src/extender.cpp) | 771 / 783 | 98.47% | 12 |
| [capi_getopt.cpp](../src/capi_getopt.cpp) | 415 / 425 | 97.65% | 10 |
| [fn_meta.cpp](../src/fn_meta.cpp) | 389 / 398 | 97.74% | 9 |
| [ast_selectors.cpp](../src/ast_selectors.cpp) | 632 / 640 | 98.75% | 8 |
| [css_imported.cpp](../src/css_imported.cpp) | 48 / 55 | 87.27% | 7 |

These ten files account for 194 of the 299 missing lines (64.88%). The full JSON
artifact records every executable, covered, and uncovered source line identity.
Remaining gaps include module/selector combinations still requiring fixtures or
investigation, invariant-guarded states, virtual-dispatch and nullable-AST
fallbacks, allocation/exception and post-open I/O defenses, hash-collision paths,
and compiler-generated cleanup identities. They are not all established dead
code. Reachable behavior and defensive checks were not deleted merely to reach
99%.

## Measurement method and limits

Only executable `file:line` identities in compiled LibSass `src/*.cpp` files are
counted. Duplicate gcov rows for a source line are unioned, and a line is covered
if any matching production row executed. Headers, test files, and SassC source
are excluded. JSON and other utility implementation files remain included.
This is line coverage, not branch coverage or a test-quality score.

Fresh production counters from the five workloads were merged using GCC
`gcov-tool`, then read with the matching GCC `gcov` and original build notes.
Counters from separately recompiled test-local implementations were not mixed
with the production translation units. Six compiled translation units emitted
no own-source executable line identities: `character.cpp`, `constants.cpp`,
`expression.cpp`, `memory_allocator.cpp`, `parser_base.cpp`, and `strings.cpp`.

Source line positions and the denominator changed, so raw old/new line numbers
were not directly compared. Identical source lines were mapped to the preceding
clean report: 118 previously uncovered unchanged lines now execute, and no mapped
line that remains executable lost its former hit. The artifact additionally
identifies 28 baseline misses in removed or rewritten spans; that number alone
is not a dead-code proof.

## Unreachable-code removals

Only internal helpers/branches with caller or control-flow evidence were removed;
no exported C API was removed. Logical changes were committed separately:

- An uncalled internal `SourceWithPath` const-reference constructor; all concrete
  source constructors select the retained rvalue or source-sharing overloads.
- Static JSON array/object readers are called only from matching opening-token
  cases; redundant mismatch arms became asserted invariants. A C++ `bool` cannot
  have a third well-defined value, so its impossible validation arm was removed.
  Real type-tag, UTF-8 and tree-integrity validation remains.
- The extender's local `first` flag was initialized false, never escaped and
  could only be assigned false again inside its impossible true branch.
- An immutable-false option-parser fallback and metadata lookup arms excluded
  because both loops immediately break when a callable becomes non-null.
- Import loading returns a non-null owned import or throws; removing its null
  fallback leaves existing successful-path assignments and lifetimes unchanged.
- Parser arms excluded by identifier/unit scanning, escape normalization,
  already-thrown plain-CSS silent-comment diagnostics and Sass blank-line
  skipping. Public regressions and supplementary old/new comparisons pass.

The native tests and full spec suite passed with these source changes. The
remaining 99% shortfall is reported rather than addressed by speculative removal.

## Unresolved probe findings

A separate nested-import probe intermittently exited with an access violation
(`0xc0000005`) against the unchanged baseline library. Its cause is not yet
established; it was excluded from passing-test coverage. The reproducer and
harness remain in `D:\cv-100-eval\reproduce_nested_import_crash.py` and
`D:\cv-100-eval\import-only.cpp`.

Module-configuration probes also expose existing Dart Sass differences: one
case fails in both implementations with different primary errors, while another
is accepted by Dart Sass but rejected by LibSass. These are not claimed as Dart
conformance. No canonical spec fixtures or evaluator production sources were
changed; details and remaining-path caveats are in
`D:\cv-100-eval\baseline-gap-analysis.txt`.
