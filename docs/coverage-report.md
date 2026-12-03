# Observed full-suite line coverage

Measured on **2026-12-03** from a clean production build and committed tests.

**23,483 / 23,652 executable C++ source lines covered: 99.29%.**
There are **169 uncovered lines**. The requested **99.5% was not reached**:
with this denominator, another **51 lines** must execute to reach it.

**The full spec suite is not green.** Both complete attempts ran all 15,341
cases, with 15,340 passing and one failure:
`spec\directives\import\nested_functions_coverage`. The previous baseline
compiler fails that same case under the same runner and fixture path. Five
exact-output direct CLI executions of the unchanged fixture pass from a short
isolated path; this does not resolve or hide the official runner failure.

The preceding clean measurement was **23,407 / 23,706 (98.74%)**, with 299
missing lines. Parallel implementation and test passes cover **90 previously
missed, unchanged source lines**, with **no mapped coverage loss**. The executable
denominator decreased by 54 after proven internal cleanup; those removals are
not additional test hits. No historical or exploratory probe counters were merged.

## Build and provenance

| Component | Revision |
| --- | --- |
| LibSass production source | `726a6e41dd7c95a802a05ab848e36e29170c3b8d` |
| LibSass final GCC and MSVC tests | `70e513439e3a4e2670a560fd35c696189679d439` |
| SassC | `e341e38f3d9f0f27e0a47f2521c326f918a3edad` |
| Sass spec | `1b1e2ed2c7ce69045904eee011b6674d621b6a03` |

- Windows x64, Strawberry GCC 13.2.0, static C++11 build.
- Production compilation used `--coverage -O0 -g`, with `-O0` last; linking used
  `--coverage`. All production objects and original notes were built from scratch.
- Production source and headers were frozen before the full workloads. The final
  committed test snapshot was verified to have identical production source and
  headers before being overlaid into the isolated build.
- Each workload used a fresh `GCOV_PREFIX` with `GCOV_PREFIX_STRIP=2`; execution
  within each counter root was serialized. Native executables used a 64 MiB stack.
- An independent MSVC Debug/AddressSanitizer library rebuilt all 97 production
  translation units. GCC and MSVC executed the same final committed test sources.

The local artifact root is `D:\cv-995-final-20261203-1354`. It contains frozen
sources, exact commands, logs, `revisions.json`, `test-revisions.json` with all
76 test-source hashes, `coverage-report.json`, `coverage-comparison.json`,
`validation-summary.json`, and reporting/validation scripts. The final matching
notes and counters are preserved in `merged-observed-counters\src`.

The six measured counter roots are `spec-rerun-counters`,
`native-aggregate-v2-counters`, `native-standalone-v2-counters`,
`stdout-counters`, `e2e-counters`, and `nested-cli-counters`. Earlier candidate
measurements, the first spec attempt, the first native pass, baseline comparison
runs and exploratory probes are excluded. The supplementary CLI fixture and
baseline/current comparison evidence are in `D:\cv-995-import-crash`; final CLI
commands, expectations and input hashes are in `nested-cli-results.json`.
The preceding baseline JSON and sources remain in
`D:\cv-99-target-20261203-1301`. Use preserved matching merged counters, not
arbitrary later counters from historical artifact directories.
Generated artifacts are not committed.

## Tests executed

| Workload | Result |
| --- | --- |
| Complete active LibSass Sass spec suite, first attempt | 15,341 attempted: 15,340 passed, 1 failed |
| Independent complete spec rerun, unchanged production | 15,341 attempted: 15,340 passed, the same case failed |
| Standard native `make test` aggregate | 48 passed; 1 skipped; all 49 targets executed |
| Every standalone native test source | 76 attempted: 71 passed, 1 skipped, 4 could not compile |
| SassC standard-stream regressions | 4 passed |
| Unicode working-directory end-to-end fixtures | 2 passed |
| Independent clean MSVC Debug/AddressSanitizer | 97 production units built; 24 suite executables completed successfully |
| Visual Studio solution build | Passed |
| Supplementary existing nested-import CLI fixture | 5 repeated executions: exact CSS and empty stderr; all passed |
| Same runner case with old and current compilers | Both fail; comparison counters excluded |

Aggregate and standalone runs overlap and must not be added as independent case
counts. C API `.c` harnesses compile as C99 and link against the newly instrumented
library. C++ harnesses also exercise callback exceptions, real allocation failures
and documented internal helper contracts. Standalone library-linked runs capture
production counters where normal recipes compile utility implementations separately.

GNU Windows import/free/write wrapping and static C++ runtime linkage enable
one-shot failure injection. Unsupported MSVC/linker/runtime subcases explicitly
skip; in particular, the entropy-provider injection requires GNU libstdc++.
`test_memory_allocator.cpp` explicitly skips with the custom allocator disabled.
Four existing legacy tests still cannot compile:

| Test | Existing blocker |
| --- | --- |
| `test_hash_mutation.cpp` | Removed `Sass::MemoryPool` API |
| `test_lurlparser.cpp` | Removed `src/memory/shared_ptr.hpp` header |
| `test_offset.cpp` | Removed `src/position.hpp` header |
| `test_source_data.cpp` | Obsolete source classes and interfaces |

All runnable native tests passed, but this is not an all-tests-passed result:
the spec failure and four legacy build blockers remain. Both spec runs emitted
the existing Node.js `DEP0190` warning. Initial logs and results were retained;
no retry was substituted silently for a failing run.

Seven new aggregate suites add:

- `test_parser_995`: 111 C99 public compiler cases for scanner boundaries,
  Sass/SCSS comments, declarations, media queries, escapes and namespaced calls.
- `test_eval_995`: mixed interpolants, forwarded-module lookup/configuration,
  complete warnings, and exact internal content/import/calculation/callable-kind
  rejection contracts using valid constructed objects.
- `test_ast_995`: child insertion/reuse and parent links, signed NaN formatting,
  root-selector weaving and an extender guard proven reachable by valid Sass.
- `test_api_995`: public diagnostic/unit-warning allocation failures, option
  ambiguity, importer ownership, file resolution, gamut convergence, string
  splitting and output-write failure recovery. A separate CWD sweep checks
  balanced allocations and exact recovery from a real capacity-boundary path.
- `test_runtime_995`: failed/short reads with exact buffer release and handle
  closure, CWD errors, deprecation identifiers, malformed JSON/UTF-8, and source-map
  validation followed by exact-output repair.
- `test_hash_seed_zero` and `test_hash_entropy_failure`: isolated seed default,
  entropy-provider exception fallback, cached reuse and explicit seed replacement.

No fabricated null-returning builtins, invalid enum values or private-layout
hacks are counted. No canonical spec fixtures were changed. Existing production-
linked JSON allocation/ownership and public C API suites continue to run.

## Largest remaining gaps

Sorted by uncovered executable source lines, not file size.

| Source | Covered / executable | Line coverage | Missing |
| --- | ---: | ---: | ---: |
| [eval.cpp](../src/eval.cpp) | 1,858 / 1,907 | 97.43% | 49 |
| [inspect.cpp](../src/inspect.cpp) | 1,160 / 1,173 | 98.89% | 13 |
| [ast_sel_weave.cpp](../src/ast_sel_weave.cpp) | 313 / 324 | 96.60% | 11 |
| [extender.cpp](../src/extender.cpp) | 772 / 783 | 98.60% | 11 |
| [fn_meta.cpp](../src/fn_meta.cpp) | 389 / 398 | 97.74% | 9 |
| [capi_getopt.cpp](../src/capi_getopt.cpp) | 418 / 425 | 98.35% | 7 |
| [environment.cpp](../src/environment.cpp) | 494 / 500 | 98.80% | 6 |
| [eval_modules.cpp](../src/eval_modules.cpp) | 499 / 504 | 99.01% | 5 |
| [parser_stylesheet.cpp](../src/parser_stylesheet.cpp) | 2,853 / 2,858 | 99.83% | 5 |
| [ast_sel_super.cpp](../src/ast_sel_super.cpp) | 299 / 303 | 98.68% | 4 |

These ten files account for 120 of 169 missing lines (71.01%). The JSON artifact
records every executable, covered and uncovered identity. Remaining gaps include
invariant and unsupported-state defenses, module/selector combinations, allocation
unwinding, post-resolution I/O races and compiler attribution. They are not all
established dead code. Reachable root-weaving/extender paths were retained and
tested; semantic discrepancies were not deleted or blessed merely to reach 99.5%.

## Measurement method and limits

Only executable `file:line` identities in compiled LibSass `src/*.cpp` files are
counted. Duplicate gcov rows are unioned; any matching production hit covers the
line. Headers, tests and SassC are excluded; JSON and utility implementations
remain included. This is line coverage, not branch coverage or a quality score.

Fresh production counters from the six workloads were merged using GCC
`gcov-tool`, then read with matching `gcov` and original notes. Counters from
separately recompiled test-local implementations were not mixed with production.
Six compiled units emit no own-source executable identities: `character.cpp`,
`constants.cpp`, `expression.cpp`, `memory_allocator.cpp`, `parser_base.cpp`,
and `strings.cpp`.

Raw old/new line numbers were not compared directly. Identical source lines were
mapped to the preceding clean report: 90 newly covered unchanged lines and zero
mapped lost hits. The artifact also identifies 38 baseline misses in removed or
rewritten spans; this number alone is not a dead-code proof. Arithmetic, source
identity, all 76 test hashes, matching GCC/MSVC test revisions and the observed
failure classification were independently checked. That verification does not
turn the failing full spec suite green.

## Unreachable-code removals

Only internal helpers/branches supported by caller or control-flow evidence were
removed; no exported C API was removed. Logical changes were committed separately:

- Duplicate JSON switch-default assertions after existing tag validation and
  exhaustive valid-tag dispatch; actual UTF-8, tag and tree defenses remain.
- Stylesheet parser alternatives excluded by earlier child handling, a sole false
  custom-property mode, guarded opening tokens, nonempty names and literal `url`.
- The unused abstract selector lvalue constructor, a repeated final CSS-parent
  cast, an already-failed calculation cast and the unordered negative-NaN check.
  Existing copy/reuse alternatives and NaN spelling are preserved.
- Bogus-selector warning alternatives whose strict/nonleading checks are identical
  after excluding leading combinators; null loaded-sheet branches where all
  production loaders/cache insertions return a non-null sheet or throw.
- A failed-output-open branch dominated by the enclosing nonzero-status early
  return, and color assertion alternatives excluded by final return-or-throw
  implementations. Reachable invalid-type diagnostics remain intact.

Other parser, evaluator and opaque C API guards were retained where they document
internal contracts, protect unsupported states or lack a complete safety proof.
The remaining 99.5% shortfall is reported rather than hidden by speculative removal.

## Unresolved findings

The official nested-import fixture fails with both old and current compilers at
the measured runner path, despite successful direct short-path CLI executions.
Its cause is not established. A separate earlier baseline nested-import probe
intermittently exited with `0xc0000005`; its reproducer remains in
`D:\cv-100-eval\reproduce_nested_import_crash.py` and `import-only.cpp`.
No claim is made that these observations have an established common root cause.

Existing module-configuration and at-root unknown-at-rule/keyframe probes also
show Dart Sass differences. These were excluded from conformance claims rather
than encoded as newly correct behavior. Details remain in
`D:\cv-100-eval\baseline-gap-analysis.txt` and `D:\cv-995-eval\evidence.txt`.
No source changes were made to address those semantic discrepancies in this pass.

The durable [investigation follow-up inventory](coverage-investigation-followups.md)
records these and other coverage-discovered leads, fresh differential controls,
uncertainty/reachability limits, and test-infrastructure follow-ups.
