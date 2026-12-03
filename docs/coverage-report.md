# Full-suite line coverage

Measured on **2026-12-03** from clean, committed-source snapshots.

**22,955 / 23,895 executable C++ source lines covered: 96.07%.**
There are **940 uncovered lines**. No historical coverage counters or exploratory
probe runs were merged into this measurement.

## Build and provenance

| Component | Revision |
| --- | --- |
| LibSass | `28cad9c0847dca2bc34a894887f3600ef42393f9` |
| SassC | `e341e38f3d9f0f27e0a47f2521c326f918a3edad` |
| Sass spec | `1b1e2ed2c7ce69045904eee011b6674d621b6a03` |

- Windows x64, Strawberry GCC 13.2.0, static C++11 build.
- Production compilation used `--coverage -O0 -g`; the final optimization flag
  was `-O0`. Linking used `--coverage`.
- The first build was interrupted. Its generated objects were cleaned using the
  project Makefiles, and all production objects were rebuilt successfully before
  any measured tests ran.
- Each test workload used a separate fresh `GCOV_PREFIX` with
  `GCOV_PREFIX_STRIP=2`. Test execution within each counter root was serialized.
- Native executables used a 64 MiB Windows stack for the release-queue test.

The local artifact directory is
`D:\cv-clean-all-tests-20261203-1202`. It contains the source snapshots,
`revisions.json`, exact build commands and effective flags, build/test logs,
`native-results.json`, `coverage-report.json`, `coverage-summary.txt`, reporting
scripts, and matching original `.gcno` files and fresh `.gcda` counters.
These generated artifacts are not committed.

## Tests executed

| Workload | Result |
| --- | --- |
| Complete active LibSass Sass spec suite | 15,341 passed; 0 failures, todos, ignored cases, or errors |
| Standard native `make test` aggregate | 28 passed; 1 skipped |
| Every standalone native test source | 57 attempted: 52 passed, 1 skipped, 4 could not compile |
| SassC standard-stream regressions | 4 passed |
| Unicode working-directory end-to-end fixtures | 2 passed |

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

All runnable tests passed. This is not a claim that every tracked test compiled.
Neither production code nor these legacy tests was changed for the measurement.
The spec runner emitted a Node.js `DEP0190` warning but exited successfully.

## Largest remaining gaps

Sorted by the number of uncovered executable source lines, not file size.

| Source | Covered / executable | Line coverage | Missing |
| --- | ---: | ---: | ---: |
| [eval.cpp](../src/eval.cpp) | 1,829 / 1,918 | 95.36% | 89 |
| [parser_stylesheet.cpp](../src/parser_stylesheet.cpp) | 2,804 / 2,884 | 97.23% | 80 |
| [inspect.cpp](../src/inspect.cpp) | 1,103 / 1,180 | 93.47% | 77 |
| [fn_colors.cpp](../src/fn_colors.cpp) | 1,419 / 1,487 | 95.43% | 68 |
| [json.cpp](../src/json.cpp) | 732 / 788 | 92.89% | 56 |
| [compiler.cpp](../src/compiler.cpp) | 474 / 512 | 92.58% | 38 |
| [capi_getopt.cpp](../src/capi_getopt.cpp) | 392 / 427 | 91.80% | 35 |
| [parser.cpp](../src/parser.cpp) | 382 / 417 | 91.61% | 35 |
| [environment.cpp](../src/environment.cpp) | 470 / 500 | 94.00% | 30 |
| [fn_maps.cpp](../src/fn_maps.cpp) | 234 / 264 | 88.64% | 30 |

These ten files account for 538 of the 940 missing lines (57.23%). The full JSON
artifact records every executable, covered, and uncovered source line identity.
An uncovered line does not by itself establish reachability or a missing
caller-visible behavior; those require investigation before adding tests.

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

Every executable source-line identity was compared with the preceding report;
the denominator and source inventory are unchanged. The earlier incremental
report had 22,954 covered lines (96.06%). This clean all-tests run independently
reproduced all of those hits and additionally covered `file.cpp:265`.
