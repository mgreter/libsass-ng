# Full-suite line coverage

Measured on **2026-12-03** from a clean production build and committed test snapshots.

**23,303 / 23,749 executable C++ source lines covered: 98.12%.**
There are **446 uncovered lines**. The requested **99% was not reached**:
with this denominator, another **209 lines** must execute to reach it.
No historical coverage counters or exploratory probe runs were merged.

The preceding clean full-suite measurement was **22,955 / 23,895 (96.07%)**,
with 940 missing lines. The new tests cover **363 previously missed, unchanged
source lines**, with **no coverage lost on mapped, still-executable lines**.
The executable denominator also decreased by 146 following proven unreachable
helper/branch cleanup; these are not 146 additional test hits.

## Build and provenance

| Component | Revision |
| --- | --- |
| LibSass production source | `34cfefef16c36a50f83d3d2db66d5d92721c0e6f` |
| LibSass final tests | `da113106a09d395a5b813202f6c8d0b18b2dc847` |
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
`D:\cv-99-final-20261203`. It contains the source snapshots,
`revisions.json`, `test-revisions.json` with test hashes, exact build commands
and effective flags, build/test logs, `native-results.json`,
`coverage-report.json`, `coverage-summary.txt`, `coverage-comparison.json`,
reporting scripts, and matching original `.gcno` files and fresh `.gcda` counters.
The report uses `native-aggregate-final-counters` and
`native-standalone-final-counters`, not the earlier native attempt counters.
The preceding baseline remains in `D:\cv-clean-all-tests-20261203-1202`.
Generated artifacts are not committed.

## Tests executed

| Workload | Result |
| --- | --- |
| Complete active LibSass Sass spec suite | 15,341 passed; 0 failures, todos, ignored cases, or errors |
| Standard native `make test` aggregate | 35 passed; 1 skipped; all 36 targets executed |
| Every standalone native test source | 63 attempted: 58 passed, 1 skipped, 4 could not compile |
| SassC standard-stream regressions | 4 passed |
| Unicode working-directory end-to-end fixtures | 2 passed |
| Independent clean MSVC Debug/AddressSanitizer library | All 97 production translation units built; 11 changed/new suites passed |
| Visual Studio solution build | Passed |
| Supplementary JSON release-encoding check | 4 valid/malformed UTF-8 cases passed; not included in coverage counters |

The aggregate and standalone runs overlap and must not be added together as
independent test-case counts. Public C API tests were compiled as C99 and linked
against the newly instrumented library. Standalone library-linked runs also
capture production counters for tests whose normal Makefile recipes compile
utility implementations separately.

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

Persistent additions cover parser/evaluator errors, nested borrowed callback
values, C++ exceptions from public callbacks, callable/calculation metadata,
environment/visitor states, locale-independent output and real allocation
failures. Runtime tests assert release-queue allocation failure and complete
cleanup, late thread-local destruction, plugin export/version rejection and
Windows path failures. GNU linker wrapping also runs the existing JSON
allocation/ownership sweeps against the actual production library; its counters
are not from a separately recompiled JSON implementation.

## Largest remaining gaps

Sorted by the number of uncovered executable source lines, not file size.

| Source | Covered / executable | Line coverage | Missing |
| --- | ---: | ---: | ---: |
| [eval.cpp](../src/eval.cpp) | 1,842 / 1,912 | 96.34% | 70 |
| [parser_stylesheet.cpp](../src/parser_stylesheet.cpp) | 2,841 / 2,878 | 98.71% | 37 |
| [inspect.cpp](../src/inspect.cpp) | 1,152 / 1,178 | 97.79% | 26 |
| [extender.cpp](../src/extender.cpp) | 765 / 788 | 97.08% | 23 |
| [environment.cpp](../src/environment.cpp) | 479 / 500 | 95.80% | 21 |
| [ast_sel_weave.cpp](../src/ast_sel_weave.cpp) | 304 / 324 | 93.83% | 20 |
| [eval_modules.cpp](../src/eval_modules.cpp) | 487 / 505 | 96.44% | 18 |
| [parser.cpp](../src/parser.cpp) | 393 / 409 | 96.09% | 16 |
| [ast_selectors.cpp](../src/ast_selectors.cpp) | 627 / 640 | 97.97% | 13 |
| [fn_meta.cpp](../src/fn_meta.cpp) | 389 / 402 | 96.77% | 13 |

These ten files account for 257 of the 446 missing lines (57.62%). The full JSON
artifact records every executable, covered, and uncovered source line identity.
Remaining gaps include module-configuration/selector combinations still needing
fixtures or investigation, invariant-guarded states, allocation/exception and
post-open I/O defenses, and potential dead paths requiring further proof.
They are not all established dead code. Reachable behavior and defensive checks
were not deleted merely to reach 99%.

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
clean report: 363 previously uncovered unchanged lines now execute, and no mapped
line that remains executable lost its former hit. The artifact additionally
identifies 129 baseline misses in removed or rewritten spans; that number alone
is not a dead-code proof.

## Unreachable-code removals

Only internal helpers/branches with caller or control-flow evidence were removed;
no exported C API was removed. Logical changes were committed separately:

- JSON's immutable-false Unicode-escaping mode and its sole-use decoder/surrogate
  writer. Tests check every non-NUL ASCII control and unchanged raw UTF-8 output.
  A separate `-DNDEBUG` JSON object with assertions enabled in its test caller
  also passed exact replacement-byte checks for malformed/truncated UTF-8.
- Uncalled legacy color-adjustment overloads, self-recursive-only optimized deep
  merge and unused angle conversion; exhaustive `round` branches were simplified
  without removing reachable diagnostics.
- Uncalled import/module/stylesheet helpers, the unused default extension
  constructor and a nonvirtual inspection helper.
- An uncalled evaluator traversal overload, unused case-sensitive identifier
  expectation, and parser/evaluator arms excluded by their existing callers or
  preceding validation. Real malformed-input and nested callback ownership paths
  remain covered.

The native tests and full spec suite passed with these source changes. The
remaining 99% shortfall is reported rather than addressed by speculative removal.
