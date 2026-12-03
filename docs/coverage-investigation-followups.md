# Coverage-discovered investigation follow-ups

Recorded 2026-12-03, after the 99.5% coverage campaign. This is an investigation
inventory, not a list of fixed bugs or a security assessment. No production fixes
are part of this documentation change.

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

## Investigate first: public behavior and recurring failures

### 1. Nested-import runner failure and a separate intermittent crash

**Status: repeated runner failure; historical intermittent access violation;
common root cause unproven.**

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

## Suggested sequence

1. Isolate the repeated nested-import runner failure; retain the crash lead as a
   separate investigation until evidence connects them.
2. Fix and regression-test stale C API execution status and input-syntax wiring,
   including CLI/public API controls and error recovery.
3. Design module-configuration and at-root semantic fixes with differential tests.
4. Reproduce path/selector effects through public entrypoints; resolve diagnostic
   and AST-preservation defects with targeted native tests.
5. Address remaining serializer/ownership hypotheses and test-infrastructure debt
   independently. Remeasure coverage only from a new documented clean snapshot.
