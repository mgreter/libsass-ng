../../test/test.scss --precision 10
sass-bench\bolt-bench.scss -I sass-bench

\breeze-gtk\src

LibSass - Sass compiler written in C++
======================================

Currently maintained by Marcel Greter ([@mgreter]) and Michael Mifsud ([@xzyfer])
Originally created by Aaron Leung ([@akhleung]) and Hampton Catlin ([@hcatlin])

[![GitHub CI](https://github.com/sass/libsass/actions/workflows/build-and-test.yml/badge.svg)](https://github.com/sass/libsass/actions/workflows/build-and-test.yml "GitHub CI")
[![Windows CI](https://ci.appveyor.com/api/projects/status/github/sass/libsass?svg=true)](https://ci.appveyor.com/project/sass/libsass/branch/master "Appveyor CI")
[![Coverage Status](https://img.shields.io/coveralls/sass/libsass.svg)](https://coveralls.io/r/sass/libsass?branch=master "Code coverage of spec tests")
[![Percentage of issues still open](http://isitmaintained.com/badge/open/sass/libsass.svg)](http://isitmaintained.com/project/sass/libsass "Percentage of issues still open")
[![Average time to resolve an issue](http://isitmaintained.com/badge/resolution/sass/libsass.svg)](http://isitmaintained.com/project/sass/libsass "Average time to resolve an issue")
[![Bountysource](https://www.bountysource.com/badge/tracker?tracker_id=283068)](https://www.bountysource.com/trackers/283068-libsass?utm_source=283068&utm_medium=shield&utm_campaign=TRACKER_BADGE "Bountysource")

**Warning:** [LibSass is deprecated](https://sass-lang.com/blog/libsass-is-deprecated).
While it will continue to receive maintenance releases indefinitely, there are no
plans to add additional features or compatibility with any new CSS or Sass features.
Projects that still use it should move onto
[Dart Sass](https://sass-lang.com/dart-sass).

[LibSass](https://github.com/sass/libsass "LibSass GitHub Project") is just a library!
If you want to use LibSass to compile Sass, you need an implementer. Some
implementations are only bindings into other programming languages. But most also
ship with a command line interface (CLI) you can use directly. There is also
[SassC](https://github.com/sass/sassc), which is the official lightweight
CLI tool built by the same people as LibSass.

### Excerpt of Supported Implementations:

- https://github.com/sass/node-sass (Node.js)
- https://github.com/sass/perl-libsass (Perl)
- https://github.com/sass/libsass-python (Python)
- https://github.com/wellington/go-libsass (Go)
- https://github.com/sass/sassc-ruby (Ruby)
- https://github.com/sass/libsass-net (C#)
- https://github.com/medialize/sass.js (JS)
- https://github.com/bit3/jsass (Java)
- https://github.com/scottdavis/sass.ex (Elixir)
- https://github.com/Youimmi/sass_compiler (Elixir)

This list does not say anything about the quality of either the listed or not listed [implementations](docs/implementations.md)!
The authors of the listed projects above are just known to work regularly together with LibSass developers.

About
-----

LibSass is a C++ port of the original Ruby Sass CSS compiler with a [C API](docs/api-doc.md).
We coded LibSass with portability and efficiency in mind. You can expect LibSass to be a lot
faster than Ruby Sass and on par or faster than the best alternative CSS compilers around.

Developing
----------

As noted above, the LibSass repository does not contain any binaries or other way to execute
LibSass. Therefore, you need an implementer to develop LibSass. Easiest is to start with
the official [SassC](http://github.com/sass/sassc) CLI wrapper. It is *guaranteed* to compile
with the latest code in LibSass master, since it is also used in the CI process. There is no
limitation here, as you may use any other LibSass implementer to test your LibSass branch!

Testing
-------

The native runner executes the [Sass-Spec](https://github.com/sass/sass-spec)
suite directly through the LibSass public C API. `./script/spec` invokes it.
The scripts in `./script` are mainly intended for CI.

`make test-native` runs the native C/C++ suites. `make test-specs` builds the
native spec runner and runs the included `sass-spec/spec` suite. `make test`
runs both aggregates, native tests first. The same targets are available from
SassC. Initialize the spec submodule before running spec tests; no npm install
is needed. Known spec diagnostic differences currently make the full aggregate
return a failure status.

With `make -j24 test-specs`, the runner uses up to 24 workers (one by default).
Override this with `SASS_SPEC_JOBS`; pass runner selection/output options through
`SASS_SPEC_ARGS` (for example, `SASS_SPEC_ARGS="--filter precision --verbose"`).
Each spec case and each native suite has a 30-second timeout by default; use
`SASS_TEST_TIMEOUT=120` with make to change it for both runners, or
`SASS_TEST_TIMEOUT=0` to disable it. An explicit `--timeout` in `SASS_SPEC_ARGS`
or `NATIVE_TEST_ARGS` takes precedence for that runner. Spec worker startup and
incomplete protocol records retain a separate 30-second deadline. Timed-out tests
fail and remaining tests continue. `make test-full` adds `--run-todo`; `make test-probe` adds `--probe-todo`.

### HRX utility

`make hrx` builds the optional `bin/hrx-util` executable (`.exe` on Windows).
`make install-hrx-util` installs it separately to `$(DESTDIR)$(PREFIX)/bin`
(or `$(DESTDIR)$(bindir)` with Autotools); normal library installation does not
install it. `hrx-util list archive.hrx`
lists entries, `hrx-util cat archive.hrx path` writes one file to standard output,
and `hrx-util pack path source [path source ...]` writes an archive to standard
output. Redirect output as needed. Pack accepts UTF-8 text and does not infer
directory entries; it rejects invalid or duplicate HRX paths. When reading archives,
duplicate paths warn on stderr and the last entry wins; file/ancestor conflicts
remain invalid. `hrx-util unpack archive.hrx new-directory` requires a destination
that does not already exist, and never overwrites existing files. Extraction uses
path-based checks and does not defend against concurrent directory replacement.
All destination path ancestors and the newly created extraction tree must be
protected from untrusted writers throughout extraction. In particular, check the
process umask and inherited ACLs: a trusted parent alone does not ensure that newly
created directories are protected. Failures can leave a partial new directory for
inspection.

### Native Sass spec runner

`make spec` (also `make spec-native`) builds `bin/test-specs` (`.exe` on Windows), an
optional runner using only LibSass's public C API. `make test-spec-native`
runs its small self-test; it does not run the full Sass spec suite. Set
`SASS_SPEC_PATH` to the Sass spec checkout (default: `sass-spec` under the
LibSass directory), or supply `--root` with the checkout's `spec` directory.
The spec checkout is a LibSass-owned submodule. From a standalone checkout,
run `git submodule update --init sass-spec`; from the Perl parent, initialize
submodules recursively. For example, from LibSass on Windows:

```text
gmake -j24 spec
bin\test-specs.exe --jobs 24 libsass\precision
```

For MSVC, build the spec runner from a Visual Studio Developer Command Prompt:

```cmd
msbuild win\native-runners.vcxproj /p:Configuration=Release /p:Platform=x64
win\build\runners\x64\Release\test-specs.exe --root sass-spec\spec --jobs 16
```

The same project builds the native test orchestrator with `/p:Runner=native`.
Its C and C++ harness controls can be built and checked as follows:

```cmd
msbuild win\native-runners.vcxproj /p:Runner=native /p:Configuration=Release /p:Platform=x64
msbuild win\native-harness.vcxproj /p:Harness=c /p:Configuration=Release /p:Platform=x64
msbuild win\native-harness.vcxproj /p:Harness=cpp /p:Configuration=Release /p:Platform=x64
win\build\runners\x64\Release\test-native.exe --verbose "%CD%\win\build\runners\x64\Release" "%CD%\test\module-comment-fixtures" no .exe - - dll test_harness
```

The MSVC projects do not yet build the other native suite executables, plugin
fixtures, or their manifest; use the existing make-based workflow for the
complete native suite.

Workers exchange their manifest and streamed results through anonymous pipes;
no runner work directory or control files are created.
Each isolated worker registers physical files and mounts owned HRX archives in a
VFS, preserving relative paths for imports and modules without extracting files.
A 64 MiB/2048-backing least-recently-used cache counts each archive as one
backing and counts all its member payload bytes once. Evicted archives reload
from disk only if their byte length and 64-bit fingerprint match the initial
read; the VFS additionally checks the full ordered path/type manifest. The
fingerprint is not a cryptographic integrity guarantee. Compiler source copies,
registration metadata and archive parsing buffers are outside these cache limits.
Case discovery in the parent also retains its own expectations outside the cache.
The inventory rejects colliding paths, symlinks, and reparse points; file and
archive reads are limited to 64 MiB and the inventory to one million paths.

By default todo cases are counted as TODO without running, and warning todos
skip only warning comparison. `--run-todo` runs both as ordinary tests with
warning comparison enabled. `--probe-todo` reports unexpectedly passing todos
as failures, counts failing case todos as TODO, and treats a failing warning todo
as a pass (upstream probes the whole comparison, not just warnings). Missing
output/error expectations are comparison failures and follow the same probe
rules. An executed case with a nonempty malformed error fixture fails even when
probing, like conflicting expectations. Ignored and version-skipped cases remain
skipped. The two switches conflict. For example:

```text
bin\test-specs.exe --root path\to\spec --probe-todo --jobs 4
make test-full SASS_SPEC_ARGS="--filter precision"
```

Run `--help` for selection and filtering options. `-v`/`--verbose` prints all
cases without progress. By default an interactive terminal displays live
carriage-return progress: an ASCII spinner, space-padded completed/total, elapsed
seconds, and failure count in stable columns, followed by one currently active case
(workers run cases in parallel). The spinner refreshes every 100ms even while a
long-running case returns no updates. Long case names are shortened with `...`; the entire line uses up
to 79 columns, leaving one column free on narrower terminals, and adapts on
subsequent updates after resizing. On completion, the current case is replaced
by `avg=0.123ms/spec max=0.456ms` (subject to terminal width), if any progress
was displayed or cases completed. Redirected and verbose output do not show average
or maximum case duration; redirected non-verbose output contains failures and the
final summary only. The two-line summary reports outcome counts through `todo=` on
the first line, followed by `regular=`, `warnings=`, `errors=`, and `elapsed=1.234s`
on the second. Categories count all selected specs (including skips/todos) by their
implementation-specific expectations: errors first, then nonempty warnings, then
regular specs. These are spec types, not failure counts. Elapsed wall time uses a
monotonic clock from startup through discovery and worker shutdown. The average is
sum of per-case elapsed times divided by the number timed, and max is the slowest
such case. Worker timings cover case processing, including compiler setup, comparison,
and cleanup, but exclude discovery, worker startup, pipe transfer, and shutdown;
parallel cases are measured independently. Passed and failed executed cases and
executed todos (including probes) count; skips, unsupported cases, and default
unexecuted todos do not. For a started, timing-eligible case terminated by a case or
protocol timeout, the parent estimates its time from receiving the start notification
to termination, including watchdog and IPC delay but not worker restart. Cases without
a result after other worker failures have no reliable duration and are excluded. Both fields are
`n/a` when no case was timed. Positional arguments always
select directories or HRX archives relative to `--root`; missing paths are errors.
Use `--filter TEXT` (or `-f TEXT`) for literal case-name substring matching.
Filter matching is case-sensitive on every platform, independently of filesystem
case-sensitivity settings.
It filters within the selected paths, or across the entire root when none are
supplied. For example, `test-specs --filter alpha core_functions/color` searches
only the color directory; `test-specs --filter precision` searches the entire root.
With no selections or filter, discovery is recursive across the entire root. Short options accepting values may
be separated (`-j 24`) or attached (`-j24`, `-rDIR`, `-fTEXT`);
`--` ends option parsing. `--jobs` bounds isolated compiler processes to
1–256; this prevents unsafe cross-thread compiler state sharing.
The runner compares complete warnings and formatted errors separately,
normalizing line endings and trailing newlines in each; this is stricter than
matching warning identifiers alone. An error fixture expects failure even when
empty. A nonempty error fixture must contain a column-zero `Error:` line; all
preceding text is the expected warnings and the remainder is the formatted error.
A warning todo skips only the warning portion in default mode, including on error
cases. If both portions differ, both diffs are shown for one failed case.
CSS comparison also retains
internal blank lines, unlike upstream's newline collapsing. Mismatches show a
bordered comparison of normalized lines, expected on the left and actual on
the right. The separator after each line number and a space is `-` for removed
expected text, `+` for added actual text, and `|` otherwise. Paired changes use
both `-` and `+`; the middle divider remains `|`. An empty number field denotes
an absent line, distinct from a numbered blank line. Both
sides share a right-aligned number width sized to the largest displayed number,
including context and insertion/deletion rows. The parent detects stdout terminal
width once and passes it to workers; redirected output uses an 80-column fallback,
as does a nonpositive width report. LibSass's
terminal API uses its default width when detection fails. Tables use at most 160 columns and
leave the last terminal column unused. Below 52 columns, rows are stacked and
labeled `E` and `A`; the minimum table width is 26, or larger if needed for very
large line numbers, which can exceed an extremely narrow terminal. Backslashes,
tabs, control bytes, literal tildes, trailing spaces
and invalid UTF-8 bytes are escaped; valid Unicode is shown as `\u{HEX}` so borders
remain aligned independent of terminal character widths. `~` marks omitted line text.
The greedy alignment uses limited lookahead and may not be a minimal diff.
Display is limited to 80 comparison rows after the first difference plus two
preceding context rows. Long changed lines may show an excerpt near the first
differing byte; a truncated diff is marked. These limits affect presentation
only, not comparison. It uses
LibSass-specific expectations when present. A canonical output/error pair or a
LibSass-specific output/error pair is rejected as conflicting, even when probing a todo; a
LibSass-specific expectation may override the opposite canonical kind.
Its deliberately limited metadata reader supports
`:precision`, `:output_style`, `:start_version`, `:todo`, `:ignore_for`, and
`:warning_todo`, not arbitrary YAML or all Perl runner options. Sequence entries
are matched case-sensitively as substrings, as in upstream Sass spec. Comments
are excluded from values; common quoted strings are supported, but not every
YAML construct. Quote numeric-leading sequence strings, which the limited reader
otherwise rejects rather than misinterpreting as YAML numbers. In common with
the Perl runner, `:start_version` is compared numerically with 3.4; descendant
values override inherited ones without cancelling an ignore. `:end_version` is
explicitly unsupported rather than silently ignored. Unsupported metadata is reported as `UNSUPPORTED` with a nonzero
exit, not ignored. The exit status is 0 for passing or skipped cases, 1 for
failures or unsupported cases, and 2 for invocation/setup errors. This runner
is not a full replacement for the Perl or upstream Sass spec runners.

A Windows run on 2026-12-03 exercised 15,341 cases with 24 workers:
15,218 passed and 123 differed in complete diagnostics (115 errors, eight
warnings). No CSS differences were reported in that run. These are recorded
failures, not skipped cases or a claim that the full suite passes. Canonical
expectations were not changed. This measurement used the VFS runner and
the LibSass-owned spec checkout at `1b1e2ed2`.

On 2026-12-04, builtin argument validation was moved before global deprecation
warnings and rectangular-space hue errors were aligned with Dart Sass. The
remaining complete-diagnostic differences were captured in LibSass-specific
expectations, without changing canonical expectations. The updated spec checkout
`59f07647f` includes three additional nested-import regressions: all **15,344 cases
passed**, with zero failures, skips, unsupported cases or todos, using 24 workers
and `SASS_HASH_SEED=12345`. All 123 originally failing cases had matching complete
LibSass stderr, and all 115 primary errors matched canonical and Dart controls.
The native aggregate completed 90 suites (89 passing, one explicit allocator
skip); MSVC built successfully, and 51 Perl HRX/ownership/plugin checks passed.
These Windows results do not establish POSIX runtime or full Dart-suite success.

A separate Windows MinGW reproduction on 2026-12-03 copied
`directives/import/nested_functions_coverage.hrx` 96 times and ran 24 workers.
Three runs using pre-VFS LibSass `4e4eaca0` had 18, 19, and 21 worker access
violations; three VFS runs had 17, 21, and 24. Debugger traces in both reached
`SharedPtr<Callable>::decRefCount` from `EnvRoot::setFunction` during nested
import evaluation. This establishes that this crash predates VFS, not that every
worker failure has the same cause. Fixes `559d6459` and `f8a80bab` on 2026-12-04
corrected dynamic callable slot allocation and nested frame lifetime. The expanded
HRX regression passed 12 seeded repetitions, and all 112 import cases passed with
seed 12345 and 24 workers. Failed workers are still reported, and completed results
are flushed before the next case.

Building
--------

To build LibSass you need GCC 4.7+ or Clang/LLVM. If your OS is older, you may need to upgrade
them first (or install clang as an alternative). On Windows, you need MinGW with GCC 4.7+ or VS 2013
Update 4+. It is also possible to build LibSass with Clang/LLVM on Windows with various build chains
and/or command line interpreters.

See the [build docs for further instructions](docs/build.md)!

Compatibility
-------------

For all intents and purposes LibSass is fully compatible with the Sass language spec. Any known
differences can be found as open issues.




About Sass
----------

Sass is a CSS pre-processor language to add on exciting, new, awesome features to CSS. Sass was
the first language of its kind and by far the most mature and up to date codebase.

Sass was originally conceived of by the co-creator of this library, Hampton Catlin ([@hcatlin]).
Most of the language has been the result of years of work by Natalie Weizenbaum ([@nex3]) and
Chris Eppstein ([@chriseppstein]).

For more information about Sass itself, please visit https://sass-lang.com

Initial development of LibSass by Aaron Leung and Hampton Catlin was supported by [Moovweb](http://www.moovweb.com).

Licensing
---------

Our [MIT license](LICENSE) is designed to be as simple and liberal as possible.

[@hcatlin]: https://github.com/hcatlin
[@akhleung]: https://github.com/akhleung
[@chriseppstein]: https://github.com/chriseppstein
[@nex3]: https://github.com/nex3
[@mgreter]: https://github.com/mgreter
[@xzyfer]: https://github.com/xzyfer
