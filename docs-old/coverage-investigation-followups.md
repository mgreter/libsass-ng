# Coverage-discovered investigation follow-ups

Recorded 2026-12-03, after the 99.5% coverage campaign. This is an investigation
inventory, not a security assessment. The original evidence is retained below;
the follow-up implementation section distinguishes subsequent fixes from open
leads and intentional compatibility differences.

## Scope and evidence

- Reviewed tree: `9fc899ba`. Frozen production archive: `726a6e41`; final measured
  test revision: `70e51343`. Later campaign commits changed tests/documentation.
- Observed GCC executable `.cpp` coverage was **23,483 / 23,652 = 99.28547%**,
  not 99.5%. There were 169 missing lines, requiring 51 additional hits at the
  same denominator. See [the coverage report](coverage-report.md).
- Two complete LibSass spec attempts each had 15,340 passes and one failure.
  The failure also reproduced with the previous baseline compiler under the
  same runner/path. Do not describe this as an entirely green test baseline.
- Fresh isolated rechecks for this inventory are preserved locally under
  `D:\cv-findings-20261203`: `inspect_findings.cpp`, `compare_language.py` and
  `language-results.json`. C++ probes linked the frozen clean archive; language
  probes used its matching SassC executable and the local Dart Sass wrapper
  previously identified as Dart Sass 1.108.2. These are supplementary probes,
  not part of the committed coverage measurement.
- Recheck output is summarized below so the leads do not depend solely on
  machine-local artifacts. Source line numbers refer to the reviewed tree and
  can move. Priorities describe investigation order, not vulnerability severity.

## Follow-up implementation (2026-12-03)

Independent API, evaluator, selector, AST/diagnostic and value/path work was
started in parallel. The following dispositions supersede the original status
labels below without erasing their baseline reproducers.

| Lead | Disposition |
| --- | --- |
| 1. Nested imports | Still open. The evaluator worker terminated before returning verified results; no crash or runner root cause was established. |
| 2. Stale C API execution status | Fixed in `2071d495`: return post-write status and detect source-map close failure. |
| 3. Compiler input syntax | Fixed in `2071d495`: compiler syntax applies to AUTO entrypoints; explicit per-import syntax wins. |
| 4. Module forwarding/configuration | Still open; no validated evaluator fix was integrated. |
| 5. At-root context | Still open; no validated evaluator fix was integrated. |
| 6. Relative paths | Fixed in `42412c8b`: recognize the entire parent component, with public source-map regression coverage. |
| 7. Selector containment | Fixed in `9bfe483a`: internal unrelated-class false positives and a separate public compound-selector false negative. |
| 8. Uppercase pseudos | Keep the case-insensitive CSS behavior as an intentional Dart-parser difference; fix lost nested extensions, specificity and semantic dispatch in `9bfe483a`. |
| 9. Boolean AST strings | Fixed in `faafba4c`: stringify the Boolean value, not pointer presence. |
| 10. Replacement quote flags | Fixed in `faafba4c`: retain quoted/unquoted state through replacement. |
| 11. Unnamed unit errors | Fixed in `faafba4c`: pass the message to the correct exception overload. |
| 12. Numeric remainder | Fixed in `87aa01f3`: truncating remainder and signed zero, consistent with the existing CSS rem contract. |
| 13. Recommendation namespace | Fixed in `faafba4c`: emit `math.max`, retaining Dart's max workaround. |
| 14. Negative-chroma branch | Shadowing confirmed, but no supported public witness; leave production serialization unchanged and add normalization controls in `990555fb`. |
| 15. Internal preconditions/lifetimes | Harden direct temporary-option construction and document source-backed diagnostic spans in `faafba4c`; source-less diagnostic rendering remains unsupported. |
| 16. Import factory ownership | Fixed in `2071d495`: transferred buffers and partial objects are guarded across allocation failure. |

### Important limits and compatibility decisions

- Findings 1, 4 and 5 are **not fixed**. The evaluator worker failed with a service
  rejection. Its incomplete patch was saved as
  `D:\cv-followup-integration-20261203\incomplete-evaluator-agent.patch`, then only
  those agent-owned partial edits were removed. The final tree retains the
  original evaluator implementation; do not mistake the saved patch for a
  reviewed or validated solution. No retry of that blocked investigation was
  attempted.
- The simple-selector helper itself has no production callers. Investigation
  additionally found a supported compound-selector false negative for `.a`
  versus `:is(.a.b)`; the fix covers both paths while preserving the original
  public `.a` versus `:is(.b)` false control.
- Uppercase `:HAS`, `:IS` and `:WHERE` continue to differ from Dart's parser.
  CSS pseudo-class names are ASCII case-insensitive, so the existing LibSass
  acceptance was not deliberately regressed. Tests now cover nested extension
  and specificity consistently. Broader parser normalization, including
  `:NTH-CHILD`, was not changed and remains a potential follow-up.
- `Number::remainder` has no production callers; its contract is aligned with
  `Calc::calc_rem`, which already uses truncating semantics. Ordinary Sass `%`
  remains distinct. This is an internal correctness fix, not a claim that public
  modulo was wrong.
- `Emitter` and `Inspect` now reject direct temporary `OutputOptions` binding at
  compile time. This intentionally rejects formerly dangling source patterns;
  it does not change object layout. Valid lvalue owners must still outlive their
  emitters, and forwarding wrappers can still hide a temporary.
- The negative-chroma branch is statically unreachable: LCH is consumed by the
  first returning branch and OKLCH by the second, regardless of the predicates'
  results. Public construction normalizes negative chroma to positive chroma
  with a 180-degree hue adjustment. Public normalization, out-of-range-lightness
  and missing-lightness controls pass, but the intended serializer branch
  behavior is not resolved by those tests. No speculative deletion was made.
- Both low-priority cleanup proofs were rechecked, but neither removal is needed
  for the behavioral fixes. They remain unapplied rather than being used to
  inflate coverage.

### Infrastructure repairs and verification

Commit `40d637df` restores current offset/source-interpolation tests and guards
MemoryPool ownership assertions with the existing custom-allocator configuration.
MemoryPool was **not removed**; it is conditionally compiled. The LUrlParser
implementation, by contrast, is entirely absent from the source inventory, so
its obsolete test and recipes were removed rather than adding an unused third-
party dependency. Three repaired suites now run in the native aggregate.

A dedicated `test_json_release` translation unit disables assertions only for
its included JSON implementation and uses explicit aborting output checks. It
verifies replacement of invalid UTF-8 bytes and valid Unicode/control escaping
under both GCC and MSVC/ASAN, without removing release-only defenses.

New `test_public_api_followups.c`, `test_api_followups_faults.cpp` and
`test_selector_followups.cpp` are wired into the aggregate in `2d143f86`.
The C API suite tests status, syntax precedence and fresh-compiler recovery;
failed compilers remain terminal. The GNU Windows fault suite checks CSS/map
write failures and import allocation ownership with a static C++ runtime. It
explicitly skips unsupported platforms rather than claiming fault injection ran.

Clean integrated snapshot and logs:
`D:\cv-followup-integration-20261203`. `integrated-source-manifest.json` records
exact hashes of tracked files plus the three new regression sources. The snapshot
matches the integrated production/test contents and leaves the canonical spec
repository unchanged. No updated coverage percentage is claimed by this work.

Final integrated verification:

- Clean GCC C++11 instrumented library and CLI build passed.
- Full isolated LibSass spec run: **15,341 runs, 15,341 passing, zero failures or
  errors**, completed in 745.945 seconds. The formerly failing nested-import
  fixture passed in this snapshot; that observation does not establish a root
  cause or resolve the separate historical intermittent crash. Full normal-runner
  success also does not establish complete stderr equality for every older case.
- All 56 native aggregate targets executed successfully; one custom-allocator
  test explicitly skipped because that allocator is disabled in this GCC build.
- Every standalone native source compiled: 78 programs passed and the one
  disabled-custom-allocator test skipped. There are no remaining compile blockers
  in this 79-source sweep; `standalone-summary.json` records the result.
- Clean MSVC Debug/ASAN rebuilt 97 production translation units and completed 38
  native regression programs, with the GNU-only fault program explicitly skipped.
- All four CLI stream tests and both Unicode-working-directory fixtures passed;
  the Visual Studio solution build passed.
- Complete LibSass suggestion stderr changed only in the intended corrections;
  both compilers accepted all tested advertised replacements with expected CSS.

`integrated-validation-results.json`, `spec-integration-result.json`,
`native-integration-result.json`, `standalone-results.json` and `msvc\result.json`
preserve the separate command/result records. Production and test hashes were
checked against the final worktree after validation; only this outcome document
changed afterward.

## Second investigation pass (2026-12-03)

This section supersedes the first-pass remaining-work descriptions where noted.
Production/test inputs and command results are frozen under
`D:\cv-followup-round2-20261203`; no new coverage percentage is claimed.

### Additional fixes and controls

- `d477e72c`: saturate list/map iterator advancement before offset addition can
  wrap, and leave singleton iterators unchanged for `+= 0`. The new bounds test
  failed against the previous archive and passes against the fixed library.
  This is an internal iterator-contract fix, not a demonstrated public Sass
  output failure.
- `8076906f`: add 21 C99 public compiler cases for deep map removal: root/deep
  removal, absent and splatted keys, empty containers, scalar/list stops and
  null/false/numeric keys. All outputs match Dart Sass with empty stderr. The
  proposed deep-remove tail cleanup is unnecessary and remains unapplied.
- `f2874e68`: fix a supported color serialization bug found while investigating
  lead 14. Out-of-range Lab/LCH lightness with a missing non-lightness channel
  must use relative color syntax to preserve the value on CSS roundtrip.
  Expanded/compressed output, alpha, normal-range and OKLab/OKLCH controls agree
  with Dart. The new regression fails against the old archive and passes after
  the fix. Negative-chroma construction still normalizes chroma and rotates hue;
  the shadowed serializer check had no supported witness and was removed. Replace
  the three one-hot component-update flags with an explicit operation enum.
- `32ef7053`: extend case-insensitive semantic dispatch to nth parsing, slotted
  and nth containment, host handling and root-like weaving, preserving source
  spelling and vendor identity. Exact CSS/error and specificity controls cover
  the change. Dart's parser still rejects some uppercase extension targets;
  LibSass intentionally retains CSS-case-insensitive behavior.
- `653aba67`: add static temporary-option construction controls plus source-backed
  debug, warning, deprecation and stack-trace tests, including diagnostics after
  the caller releases its source handle. No supported failing forwarding path
  was found, so no ownership or ABI redesign was introduced.
- `bd702ee7`: include iterator, public map and color regressions in the native
  aggregate; existing selector and diagnostic suites already run there.

### Residual limitations and historical diagnostics

- Evaluator leads 1, 4 and 5 remain open and were not retried. The incomplete
  service-rejected patch remains excluded.
- Generic pseudo identity was case-sensitive in this historical pass. Follow-up
  commit `d17037be` folds pseudo names consistently for equality, ordering and
  hashing, while preserving case-sensitive arguments and output spelling.
- Borrowed output owners must outlive emitters, including moved emitters.
  Arbitrary forwarding/conversion wrappers can hide temporary options. Rendering
  source-less diagnostic spans remains unsupported. Tests enforce the supported
  contract rather than inventing a public failure or a success-shaped fallback.
- Historical complete-stderr audit: 201 cases in 26 older archives, no skipped
  cases. Twelve fixture differences were solely extra pre-error warnings: five
  `color-opacity` and seven `global-builtin`; every error suffix matched exactly
  after CRLF and trailing-newline normalization. Previous and final clean
  compilers produced the same counts. Fresh Dart Sass 1.108.2 controls suppress
  alpha/opacity invalid-type and darken invalid-arity warnings but emit a
  global-builtin warning for invalid-color darken.
- Follow-up verification (2026-12-04): the five color-opacity differences were
  emitted before color type validation. The module `color.alpha(1)` and
  `color.opacity(var(--c))` Dart Sass 1.108.2 control outputs contain only a type
  error, so module `alphaOne` and `opacity` deprecations now follow type
  validation; valid legacy module calls still warn. Global aliases retain their
  prior warning order. The new `test_logger_diagnostics` cases cover both error
  controls and both valid calls. The historical global-builtin count is also
  stale: two of seven were arity errors; current native controls show missing
  and extra `darken` arguments emit no warning while the invalid color argument
  still warns, matching Dart Sass 1.108.2. No global warning policy was changed.
  A fresh complete-stderr audit of the same 201 cases found 10 differences before
  this fix and five afterward, with no new differing cases. The five remaining
  differences are global-builtin warnings also emitted by Dart for those inputs.
  Error suffixes matched the fixtures after CRLF and trailing-newline normalization.
  Canonical fixtures were left unchanged.
- Later correction (2026-12-04): Dart Sass 1.108.2 predates the `color-opacity`
  deprecation introduced in 1.109. Dart Sass 1.109.0-dev at `cc5ec0d0` emits the
  warning before invalid module color arguments fail. LibSass now follows that
  order while retaining the non-legacy alpha error and Microsoft-filter exception;
  the existing canonical and LibSass-specific fixtures remain unchanged.

### Clean second-pass verification

- Clean GCC C++11 instrumented library/CLI build passed.
- All 59 native aggregate targets executed; one custom-allocator test explicitly
  skipped because that allocator is disabled in this GCC configuration.
- Standalone sweep: 81 programs passed, one custom-allocator program skipped;
  all 82 sources compiled.
- Clean MSVC Debug/AddressSanitizer: 97 production translation units and 41
  regression programs completed; the GNU-only fault suite explicitly skipped.
- Optimized `-O2 -DNDEBUG` production library plus nine assertion-enabled native
  suites passed, including color, iterator, map, selector and diagnostic controls.
  Initial validation setup omitted the empty CLI output directory; recreating it
  repaired the link. A Debug-only JSON exception assertion in the broad runtime
  suite is incompatible with a Release library, so that suite is not counted in
  this Release matrix. The dedicated JSON Release suite verifies replacement
  behavior instead; the broad runtime suite passed against the Debug library.
- Full isolated LibSass spec run: **15,341 runs, 15,341 passing, zero failures or
  errors**, completed in 559.125 seconds. This normal-runner result is distinct
  from the complete-stderr comparison above.
- Four CLI stream tests, both Unicode-working-directory fixtures and the Visual
  Studio solution build passed. Snapshot hashes matched final production/tests;
  the authoritative spec revision and fixtures were not modified.

## Original inventory: public behavior and recurring failures

### 1. Nested-import runner failure and a separate intermittent crash

**Update (2026-12-04):** the seeded native-runner access violation was fixed in
`559d6459` and `f8a80bab`. Dynamic import exposure must allocate callable slots
without moving the active frame base; internal scopes must not allocate slots
whose teardown deliberately does not pop them. The original crash reproduced
against the baseline archive; the expanded function/mixin HRX regression passed
12 seeded repetitions after the fix, and all 112 import cases passed with seed
12345 and 24 workers. Dart Sass matched all four expanded cases. This resolves
the reproduced callable-slot crash, not every possible historical runner failure.
The original evidence below is retained for provenance.

**Historical status: repeated runner failure; intermittent access violation;
common root cause then unproven.**

The official `spec\directives\import\nested_functions_coverage` fixture failed
in both full runs. Both the old baseline and current compiler fail through the
same runner at that path. Direct short-path CLI executions of the unchanged
fixture pass, including five final measured executions. The essential fixture is:

```scss
// input.scss
 a { @import "other"; x: one(); y: two(); }
// _other.scss
@function one() { @return 1; }
@function two() { @return 2; }
```

Expected CSS is `a { x: 1; y: 2; }` with expanded formatting. Separately, earlier
nested imports containing multiple functions/mixins intermittently exited with
`0xc0000005`. Do not assume that crash explains the official runner failure.
Compare cwd, load paths, source paths and invocation first; then investigate
function/mixin scope offsets and ownership if the crash can be isolated.

Evidence: `D:\cv-995-import-crash\runner-fixture-comparison.json`,
`existing-fixture-comparison.json`,
`D:\cv-995-final-20261203-1354\nested-cli-results.json`, and
`D:\cv-100-eval\reproduce_nested_import_crash.py` / `import-only.cpp`.

### 2. C API execution reports stale success after output failure

**Status: freshly reproduced through the public C API; high confidence.**

Compile `.x {a: b}` using a content import, set the output path to a file inside
an existing working directory's nonexistent child directory, then call
`sass_compiler_execute`. The fresh probe reports:

```text
execute-return=0 status=1
```

`src\capi_compiler.cpp:415-448` captures status before writing CSS/source maps
and subsequently checks/returns the saved value. Callers relying on the return
value can mistake an output failure for success. Investigate both CSS and map
write failures, the CLI exit status, diagnostics, and successful retry behavior.
Preserve the distinction between rendering output and writing it.

### 3. Compiler input-syntax option appears unwired

**Status: fresh public API failure plus source-supported wiring gap.**

Create an AUTO content import of `.x\n  color: red\n` with path `forced.scss`;
set `sass_compiler_set_input_syntax(..., SASS_IMPORT_SASS)` before parsing.
The fresh probe fails with `expected "{".` rather than parsing indented Sass.
`src\capi_import.cpp:58-72` creates this import with AUTO syntax, so the case is
not an explicitly SCSS-typed import being deliberately overridden.

`input_syntax` has setters in `src\capi_compiler.cpp:513-518` and
`src\capi_getopt.cpp:166`, but the source search found no consumption in parser
dispatch (`src\compiler.cpp:734-752`). The internal option comment says it
applies to an AUTO entrypoint. Verify when AUTO is resolved, compare the direct
per-import syntax setter as a control, and check all exposed entrypoint/CLI
surfaces. Also review the public setter's copied output-style documentation.

### 4. Module forwarding/configuration rejects a Dart-accepted case

**Status: freshly reproduced against both implementations.**

```scss
// _a.scss
$x: 1; $x: 2 !default;
// _b.scss
$x: 2 !default; @forward "a";
// input.scss
@use "a"; @use "b" with ($x: 3);
```

Dart succeeds; LibSass errors that the forwarded module was already loaded and
cannot be configured. Inspect `ConflictsWithConfig` / `IsCompatibleConfig` around
`src\eval_modules.cpp:484-497`, particularly whether a value should actually be
forwarded after the receiving module consumes its configuration.

There is also a historical diagnostic-priority lead: a different case where both
implementations reject configuration, but LibSass reports already-loaded while
Dart identifies a variable lacking `!default`. Recover the exact probe from
`D:\cv-100-eval` before treating it as independently reproduced. Do not remove
variable names from LibSass's descriptive diagnostics to match Dart wording.

### 5. At-root loses unknown-at-rule/keyframe context

**Status: two fresh differential reproductions; root cause remains a hypothesis.**

- `@foo {@at-root (with: foo) {x:y}}`: LibSass errors that declarations require
  style rules; Dart emits `@foo { x: y; }`.
- `@keyframes x {from {@at-root (with: keyframes) {to {x:y}}}}`: LibSass emits
  a `to` keyframe; Dart rejects style rules within keyframe blocks.

`src\eval.cpp:2642-2645` unconditionally resets the two context flags before
processing the retained parents. Inspect the complete bubbling/retention logic
before changing flags. Nearby flag-saving code belongs to a different step and
is not proof that the discrepancy has been fixed. The uncovered context paths
must not be deleted merely because ordinary probes do not reach them.

### 6. Relative-path handling confuses `..foo` with a parent segment

**Status: freshly reproduced in the path helper; public impact needs a fixture.**

```text
abs2rel("C:/base/file", "C:/base/..foo/", "C:/")
observed: file
expected: ../file
```

`src\file.cpp:540-551` compares the first two characters of a path component
with `..`, rather than the complete component. Check source-map URLs and
relative diagnostic/import paths using actual `..foo` directories. Add controls
for exact `..`, sibling directories, drive roots and separators. This is a
behavioral lead, not permission to normalize unrelated path handling.

## Additional reproduced implementation/diagnostic leads

### 7. Internal simple-selector superselector false positive

**Status: freshly reproduced internally; the obvious public example is correct.**

A class selector `a` tested directly against an `is` pseudo whose selector is
class `b` reports true. In `src\ast_sel_super.cpp:65-96`, the nested containment
check is commented out before an unconditional true return for matching shapes.
However, the public `selector.is-superselector(".a", ":is(.b)")` returns false
in both compilers. Do not report that public expression as broken.

Trace supported callers of the simple-selector helper and test extension,
compound selectors, `:where`, `:has` and comma lists to determine whether the
internal discrepancy has caller-visible effects before prioritizing a fix.

### 8. Uppercase selector-pseudo extension differs from Dart

**Status: fresh public difference; intended compatibility policy unresolved.**

```scss
:HAS(.a) {x:y} .b {@extend .a}
```

LibSass emits `:HAS(.a, .b) { x: y; }`; Dart errors that the target selector was
not found. The lowercase `:has` control extends successfully in both. Earlier
notes attributed uppercase behavior too broadly to a missing extension; that is
not what this fresh example shows. Inspect normalization/case-sensitive dispatch
in `src\ast_selectors.cpp` and `src\extender.cpp:1707-1785`, compare `:IS`,
`:WHERE` and vendor-prefixed forms, and decide the compatibility contract rather
than automatically changing either canonical expectations or LibSass behavior.

### 9. False Boolean AST expression stringifies as true

**Status: freshly reproduced; expression string/debug representation only.**

`BooleanExpression` holding an allocated false `Boolean` prints `true` from
`toString()`. `src\ast_expressions.cpp:82-84` tests the `BooleanObj` pointer
rather than its contained Boolean value (`src\ast_expressions.hpp:175-186`).
Trace diagnostic/recommendation consumers. This is not evidence that ordinary
Sass false values evaluate as true.

### 10. Replacement visitor drops a string's quote flag

**Status: freshly reproduced on a valid internal AST clone.**

A quoted `StringExpression` passed through an unchanged `ReplaceExpressionVisitor`
comes back with `hasQuotes` false: `quoted-original=1 quoted-clone=0`.
`src\replace_expressions.cpp:109-112` omits the constructor's quote flag, whose
default is false (`src\ast_expressions.hpp:223-226`). Trace production visitor
users and assert quote/interpolation preservation, not merely clone type/text.

### 11. Unnamed unit-missing exception has malformed text

**Status: freshly reproduced internally; public reachability not established.**

An unnamed `UnitMissing` for value 5 and required unit px yields:

```text
$Expected 5 to have unit "px".:
```

`src\exceptions.cpp:119-123` passes the intended message as the name argument
of the named `SassScriptException` overload (`375-377`). The named UnitMissing
constructor does not have the same ordering issue. Check valid callers and test
both overloads with exact primary diagnostics before changing shared formatting.

### 12. Numeric remainder contract and signed zero need clarification

**Status: fresh observations; intended internal contract not yet established.**

`Number::remainder(5, 3)` returns -1; `remainder(-6, 3)` loses the negative-zero
sign. `src\ast_values.cpp:686-696` uses nearest-even `std::remainder`, and its
zero alternative is integer `-0`, not floating-point negative zero. See also
`898-905`. Determine whether this helper intends IEEE nearest-even remainder or
truncating remainder before fixing semantics. Existing 4/3 and -6/3 value-only
checks do not distinguish these contracts. Ordinary Sass `%` uses the separate
modulo operation; do not claim that public operator is broken from this probe.

### 13. Slash-division recommendation contains `math::max`

**Status: fresh complete-stderr comparison; narrower than the original suspicion.**

`a {x: (5 % 3)/2}` produces the same CSS in both implementations. LibSass's
warning includes `calc((math::max(5 % 3)) / 2)`; Dart's includes
`calc((math.max(5 % 3)) / 2)`. Both also recommend `math.div(5 % 3, 2)`.

The max wrapper itself is shared with Dart and is not established as incorrect.
The actionable lead is LibSass's namespace separator/rendering in the suggested
code. Trace `src\expr_to_calc.cpp:13-19` and function-expression stringification;
verify that every advertised replacement parses and preserves the result. A test
that only checks the leading `math.div` recommendation misses this discrepancy.

## Source-supported leads needing a valid public witness

### 14. Negative-chroma serialization branch is shadowed

`src\inspect.cpp:1578-1597` handles lab/lch first, then oklab/oklch, then tries
to handle negative chroma for lch/oklch. The last branch cannot be selected.
Earlier construction/normalization may restrict the values reaching it, so no
public output defect is claimed yet. Check negative chroma, out-of-range
lightness, missing channels and relative-color serialization jointly. Do not
merely delete the branch for coverage: it may represent intended behavior that
must be combined with the lightness checks.

### 15. Internal diagnostic preconditions and borrowed-option lifetimes

During test development, rendering diagnostics with a source-less `SourceSpan()`
failed; using a real source or `SourceSpan::internal32` made the tests valid.
Separately, ASAN caught a test constructing `Inspect(OutputOptions(...))` with a
temporary. The emitter retains `const OutputOptions&`
(`src\emitter.hpp:46`), so the test was fixed by keeping the owner alive.

These are internal API/lifetime-hardening leads, not reproduced valid-public-C-API
bugs. Consider documenting/enforcing the preconditions or preventing temporary
option binding. Future probes must not count an invalid test's crash as a new
compiler regression.

### 16. Import-factory allocation-failure ownership TODO

`src\capi_import.cpp:78-95` explicitly notes that owned `source`/`srcmap`
buffers may leak if import creation fails. This was noticed while checking the
AUTO-import constructor; no leak was reproduced in this inventory. Inspect
partial construction and ownership transfer under each allocation failure,
including what the public API promises on failure. Extend the public C harness
if the existing allocation tests do not establish this contract.

## Test infrastructure and coverage follow-ups

- **Four legacy standalone test sources do not compile against the current
  interfaces:** `test_hash_mutation.cpp` refers to removed MemoryPool machinery;
  `test_lurlparser.cpp` to removed `memory/shared_ptr.hpp`; `test_offset.cpp` to
  removed `position.hpp`; and `test_source_data.cpp` to obsolete source classes.
  Port meaningful assertions or establish obsolescence explicitly. Do not count
  these sources as passing. The final standalone sweep had 71 passes, one skip
  and these four compile blockers out of 76 attempts.
- **Release-only defenses need a separate validation matrix.** Debug assertions
  can make release fallback paths unreachable in an instrumented Debug run;
  JSON's invalid-UTF-8 fallback is one example. Validate release behavior rather
  than removing it to satisfy a Debug coverage target. Allocation interception
  also depends on static versus dynamic C++ runtime linkage.
- **Inspect exact coverage identities before interpreting a missing line.** An
  SCSS else-scanner lambda declaration was marked missing while its callback ran
  seven times with all blocks covered. Conversely, the working-directory helper's
  closing brace represented a real allocation-unwind path and was eventually
  covered with the correct capacity boundary/static runtime. Neither all braces
  nor all lambda markers can be dismissed as artifacts.
- **Keep counter/source provenance immutable.** A prior exploratory probe wrote
  counters to an older baseline root without GCOV_PREFIX. Do not re-merge arbitrary
  later counters from that root. The final report uses the preserved matching
  merged-observed counters and source/test manifests. All fresh inventory probes
  used separate counter roots and do not update the measured percentage.
- **Do not force invalid states for coverage.** Valid internal contract tests are
  useful, but they do not prove a diagnostic is reachable from supported Sass or
  the public C API. Avoid fabricated null-returning builtins, invalid enum casts,
  private-layout manipulation and assertions that bless known wrong results.
  File-open races and allocation failures remain reachable defenses even when
  normal spec inputs cannot force them.
- **Hash collision probing must use the actual key hash.** The relevant EnvKey
  path uses a 64-bit hash; a search assuming a 32-bit seed/collision space does not
  establish reachability or deadness.
- **Two low-priority cleanup proposals were not applied after source freeze:**
  the one-hot flag call sites of `_updateComponents` near `src\fn_colors.cpp:3301`
  and the deep-remove loop near `src\fn_maps.cpp:446`. Proof proposals are in
  `D:\cv-995-api\results.json` under `unapplied_proof_proposals`. Recheck every
  current caller/control-flow exit before treating either as removable code.
- **Broader historical stderr drift remains separate from new failures.** Older
  diagnostic cases and local Dart-version warning differences were deliberately
  not rewritten to make a run green. Compare complete stderr, establish the
  canonical compiler version, and separate reasonable implementation differences
  from actual behavior bugs before changing expectations.

## Further investigation handoff (2026-12-03, after second pass)

This is the consolidated remaining inventory, not a new claim of discovered
production failures. The previous fixes and their full-suite results remain
valid. Keep reproduced differences, unsupported internal usage and suggested
next experiments distinct. No further production investigation was performed
while preparing this handoff.

### Correctness and compatibility priorities

1. **Generic pseudo identity, hashing and ordering (resolved 2026-12-04).**
   Commit `d17037be` makes pseudo names ASCII-case-insensitive consistently in
   equality, hashing and ordering. The change intentionally differs from Dart
   Sass 1.108.2 for mixed-case selector operations; arguments and distinct vendor
   prefixes remain distinct. Both baseline and modified builds passed 1,381
   selector-related specs, and targeted public and internal controls passed.
2. **Module forwarding/configuration (reproduced, still blocked).** Preserve
   original lead 4 and its configuration-consumption reproducer. Separately
   recover the diagnostic-priority probe before claiming it is reproduced.
   Descriptive variable names must remain in errors. Do not retry the rejected
   evaluator task or apply its incomplete patch through another route.
3. **At-root retained contexts (reproduced, still blocked).** Original lead 5
   records opposite-direction discrepancies for unknown at-rules and keyframes.
   They need separate expected outcomes, not a blanket flag reset/reinstatement.
   No evaluator fix was integrated.
4. **Nested-import intermittency (historical, not currently reproduced).** Both
   subsequent clean full spec runs pass the old fixture. This does not explain
   the historical access violation. Preserve invocation/path evidence and do
   not conflate an earlier runner failure with a proven lifetime root cause.
5. **Pre-error warning ordering (measured compatibility difference).** The bounded
   full-stderr audit found 12 differences out of 201 cases; all primary error
   suffixes match. Dart agrees with some LibSass pre-error global warnings and
   suppresses others. Compare argument-count/type validation versus deprecation
   emission per builtin before choosing production changes or complete
   implementation-specific fixtures. This remains separate from the blocked
   evaluator work; no retry is implied by recording it.
6. **Borrowed options and source-backed diagnostics (internal contract only).**
   Direct temporary construction is rejected, but forwarding/conversions and
   moved emitters still rely on owner lifetime. Source-less rendering remains
   unsupported. A valid failing production caller is needed before an ownership
   redesign; existing invalid test setups are not public API bug witnesses.
7. **Broader color roundtrip matrix (proposed experiment, not a found bug).** The
   new regression covers lightness 110%, selected missing channels, alpha and
   expanded/compressed syntax. Extend to negative lightness, exact 0/100%
   boundaries, missing lightness/alpha and combinations across Lab/LCH/OKLab/
   OKLCH. Check channel/missingness preservation, not only that emitted CSS
   reparses or contains relative syntax. Do not assume CSS clamping and Sass
   normalization should be identical, or change intentional OK-space behavior
   without differential evidence.

### Persistent validation gaps worth addressing

**Native harness update (2026-12-03):** items 8 and the native-runner/Release
portion of item 9 below are now addressed. The repository-authored MIT C harness
registers 228 named cases in 14 C suites (1,877 assertions in the validated
configuration). Native Makefile discovery includes every C/C++ test source,
standalone and linked JSON variants, and harness controls. Both LibSass and SassC
`make test` delegate exclusively to that aggregate and inherit the GNU make
jobserver. Validated serial, four-job and optimized NDEBUG runs each complete
84 suites: 83 pass and the disabled-custom-allocator suite explicitly skips.
Parent rechecks observed maximum active suite counts of one and four for `-j1`
and `-j4`. Assertions remain active without changing ABI-affecting NDEBUG;
known external archive DEBUG/NDEBUG mismatches are rejected when metadata exists.
See [native test documentation](build-with-makefiles.md#run-native-cc-tests).

Full MSVC/ASAN orchestration and CI-platform coverage remain separate follow-ups.
The C harness passed standalone MSVC Release controls, and the Visual Studio
solution builds, but that is not a full MSVC native-suite run. Autotools delegation
and distribution inputs were updated but not regenerated or executed because
Autotools is unavailable in this environment. No Sass specs were run or modified
for this native-only task.

**Counter provenance incident:** during harness development, one diagnostic
execution omitted GCOV_PREFIX and updated 87 original `.gcda` files under
`D:\cv-followup-round2-20261203\clean\src`. That root's raw counters are no longer
pristine; do not reuse them for a clean coverage measurement. Its library archive
was unchanged. Subsequent instrumented runs, including parent verification, used
owned redirected counters. No restoration or coverage percentage is claimed.
Validation logs and the frozen implementation manifest are under
`test\build\native-validation`; these generated artifacts are not repository inputs.

The descriptions below retain the original inventory for provenance:

8. **Standalone sources are not all in the native Makefile.** A current inventory
   finds 17 `test_*.cpp` sources whose names never appear in `test\Makefile`:
   `test_btree_iterator`, `test_color_hex`, `test_compact_layout_state`,
   `test_debugger_hex`, `test_enum_fallbacks`, `test_fast_float_features`,
   `test_hash_seed`, `test_interface_destruction`, `test_logger_diagnostics`,
   `test_map_iterator`, `test_module_comment_imports`, `test_ordered_hash_lookup`,
   `test_rest_arguments`, `test_small_vector_capacity`, `test_string_insert`,
   `test_superselector`, and `test_unicode`. All passed the manual standalone
   sweep, but the normal native aggregate does not name them. Also check existing
   named targets that are not aggregate prerequisites before wiring everything;
   source counts and target counts are not interchangeable. This establishes a
   native-Makefile discovery gap, not that every CI system omits these tests.
9. **Make cross-configuration validation reproducible in the repository.** The
   complete standalone sweep, 97-TU MSVC/ASAN build and nine-suite optimized
   Release matrix are orchestrated by local session scripts, not a new committed
   runner. Preserve their commands/inventory in supported tooling and confirm CI
   discovery rather than relying on this machine's successful run. Keep test
   assertions enabled when validating an NDEBUG production library. The broad
   runtime suite currently selects JSON expectations using the test translation
   unit's NDEBUG, which can disagree with the linked library; split or explicitly
   describe library-mode expectations instead of disabling all test assertions.
10. **Allocator and fault-injection configuration matrix.** The default GCC
    standalone run skips the custom-allocator test; MSVC explicitly skips the
    GNU-wrapper fault suite. Results do not establish the cross-product of
    allocator enabled/disabled, static/dynamic runtime and compiler/platform.
    Validate supported combinations before changing allocator/container ownership
    or failure handling; do not mark unsupported interception as exercised.
11. **Fresh coverage and diagnostic provenance.** The 99.28547% measurement
    predates both fix rounds, and the 201-case complete-stderr audit is not a full
    spec diagnostic audit. Remeasure only with matching clean sources, compiler
    options, discovered tests and isolated counters. Preserve Debug/Release and
    platform skip distinctions; passing all normal specs is not proof of complete
    warning/trace equality.
12. **Investigate older make compatibility (user-requested follow-up).** Check
    whether the LibSass, SassC and native-test Makefiles can support older GNU
    make versions, including the installed UnxUtils GNU make 3.78.1. Inventory
    version-dependent features such as `$(file ...)` and `.RECIPEPREFIX`, assess
    practical alternatives, and verify cmd/POSIX recipes and parallel scheduling
    before lowering the current GNU make 4.0 minimum. This records an investigation
    request, not a promise of compatibility or a request to implement it now.
13. **Actual-checkout native test failure and long runtime (user report).** Running
    `gmake test` from the actual LibSass directory appears to fail, and one or
    more tests take a long time. Reported 2026-12-03; failing suite(s), elapsed
    times and root cause have not been independently established. Reproduce in
    that checkout with its current environment, recipe shell, library/test flags
    and build products; capture full output, exit status and per-suite timing.
    Distinguish slow compilation from slow test execution and a hang from a
    legitimately expensive case. Earlier passing isolated or parallel runs do
    not invalidate this report. This is a recorded follow-up, not an investigation
    or fix performed while adding the note.
14. **Quieter default native-test output with opt-in verbosity (user request).**
    Reduce routine output from `make test` while providing an explicit option
    to enable verbose/debug output when wanted. Keep failures, explicit skips
    and a useful result summary visible; preserve detailed logs for diagnosis.
    Apply the behavior consistently to cmd and POSIX runners without changing
    exit status or make-controlled parallelism. The option name and output
    format remain to be designed; this note does not implement the change.
15. **Deferred VFS path binding (user-requested design follow-up).** Relative
    registration and HRX mount paths currently resolve against the VFS base,
    which defaults to CWD at VFS creation. Consider an opt-in mode that retains
    relative paths until first compiler attachment, then binds the VFS to that
    compiler's CWD. Decide collision handling, standalone lookup before binding,
    sharing across compilers, and whether later attachment may ever rebase it.
    Absolute paths should remain unchanged. Disk-backed HRX source paths may
    require deferred mounting, whereas already parsed archives do not. Keep
    current behavior unchanged until the user finishes considering the design;
    this is a TODO, not approval to implement the suggested mode.
16. **Thorough native-test versus HRX-spec audit (user-requested follow-up).**
    Review the entire native C/C++ suite for Sass-language behavior that belongs
    in feature-oriented HRX specs instead. The focused 2026-12-03 review covered
    only recent content-ownership tests and found no obvious migration candidates;
    it does not establish that the broader suite is appropriately partitioned.
    Keep API-specific ownership, allocation failure, callback, pinning and lifetime
    assertions native, including CSS output used as an API-behavior witness.
    Move genuinely language-only cases without losing their assertions, validate
    with Dart Sass and LibSass, and preserve complete implementation-specific
    diagnostics where needed. This note requests a future audit, not work now.
17. **Memory mapping and further C-API ideas (recorded 2026-12-04).** Investigate
    later; none of these suggestions is approval to implement or a measured gain.
    - Start with cache statistics and lookup provenance: hits, misses, loads,
      evictions, limit failures, pinned bytes, and local/ancestor/disk origin.
    - Benchmark a mapped VFS loader against ordinary reads with one and 24
      workers, cold/warm caches, startup/throughput, allocations, page faults,
      and private/shared memory. Existing release callbacks can unmap buffers,
      but parser input still copies into terminated storage. Current lookup
      measurements do not establish I/O or copying as the bottleneck.
    - Consider immutable offset-indexed HRX views and a shared archive/index
      across workers only if measurements justify the larger redesign. HRX
      currently copies eagerly and its content accessors promise NUL termination;
      mapped slices need explicit length, lifetime and pinned-backing contracts.
      Count each mapping once as logical bytes, not actual resident RAM. Address
      empty files, Windows locks, truncation/replacement, identity validation,
      address-space limits and portable read-and-copy fallback. Keep IPC as pipes
      unless profiling demonstrates a reason to add shared-memory synchronization.
    - Other candidates: local unregister (revealing ancestor entries), optional
      overlay tombstones, transactional bulk registration with failing-entry
      details, explicit read-only namespace freeze, VFS path enumeration, HRX
      path lookup and streaming serialization, reusable path normalization, and
      structured diagnostics/runner results. Define cache invalidation, ordering,
      shadowing, ownership and errors before adding these APIs. Keep spec-specific
      YAML logic in the runner unless another client needs it.

**Deprioritized:** the deep-remove tail cleanup has no demonstrated behavioral
benefit; the shadowed color branch and one-hot color flags are already resolved.
Do not reopen fixed Boolean/quote/path/status/remainder defects merely because
original historical descriptions remain earlier in this document.

## Remaining follow-up sequence

1. Resume evaluator work only when the blocked investigation can be performed
   through an available, permitted workflow. Keep the repeated nested-import
   runner failure separate from the intermittent crash until evidence connects
   them. Do not apply the incomplete saved patch as a shortcut.
2. Design and verify module-configuration and at-root semantic fixes; retain
   descriptive variable names and full differential diagnostics.
3. Generic pseudo equality, hashing and ordering were addressed in `d17037be`;
   preserve the associated mixed-case and case-sensitive argument controls.
4. Consider stronger enforcement of source-backed diagnostic spans and borrowed
   option lifetimes through arbitrary forwarding wrappers only when a supported
   failing caller justifies the ownership change.
5. Keep historical pre-error warning drift separate from new failures and from
   optional cleanup. The color serializer lead is resolved by the second-pass
   roundtrip fix; map cleanup is not needed. Remeasure coverage only from a new
   documented clean snapshot.
