# Native Sass spec runner

The native runner checks the [Sass spec](https://github.com/sass/sass-spec)
through LibSass's public C API. It supports directories and HRX archives without
extracting them, but is not a complete replacement for the upstream or Perl
runners. For the native C/C++ tests and other workflows, see
[Developing and testing](developing.md).

## Get started

Initialize the LibSass-owned spec submodule from the LibSass root:

```sh
git submodule update --init sass-spec
make -j32 test-specs
```

The native runner needs neither Ruby nor npm. `make -j32 spec` (also
`spec-native`) builds `bin/test-specs` without running the suite;
`make -j32 test-spec-native` runs only its small self-test. Use
`SASS_SPEC_PATH` for a different spec checkout. When invoking the executable
itself, `--root` points to the checkout's `spec` directory.

On Windows the executable is `bin\test-specs.exe`. The MSVC project can build
it from a Visual Studio Developer Command Prompt:

```cmd
msbuild win\native-runners.vcxproj /p:Configuration=Release /p:Platform=x64
win\build\runners\x64\Release\test-specs.exe --root sass-spec\spec --jobs 16
```

The MSVC native projects have [test-inventory limitations](developing.md#msvc-projects).

## Select cases and control execution

```sh
make -j32 test-specs SASS_SPEC_JOBS=8 \
  SASS_SPEC_ARGS='--filter alpha core_functions/color'
make -j32 test-full SASS_SPEC_ARGS='--filter precision'
make -j32 test-probe SASS_SPEC_ARGS='--filter precision'
```

Positional paths select directories or HRX archives relative to the spec root;
missing paths are errors. `--filter TEXT` or `-f TEXT` matches case names by a
case-sensitive literal substring, within selected paths or across the whole root.
Without a selection or filter, discovery is recursive. Short options with values
may be separated or attached (`-j 24`, `-j24`, `-rDIR`, `-fTEXT`); `--` ends
option parsing. Run `test-specs --help` for all options.

`--jobs` selects 1–256 isolated worker processes. GNU Make's parallelism is used
by default; `SASS_SPEC_JOBS` overrides it. Each case has a 30-second timeout by
default. Set `SASS_TEST_TIMEOUT=120` in Make, `SASS_TEST_TIMEOUT=0` to disable
it, or pass `--timeout` directly; the explicit runner option takes precedence.
Worker startup and incomplete protocol records have a separate inactivity deadline,
which defaults to 30 seconds and cannot be disabled. On slow systems, for example
under emulation, increase it explicitly with a positive integer number of seconds:

```sh
make -j32 test-specs SASS_SPEC_ARGS='--protocol-timeout=300'
```

This also applies to worker shutdown and remains in force when case timeouts are
disabled. It does not change the case deadline. Timed-out cases fail, and remaining
cases continue.

## Todo and comparison behavior

By default, case todos are counted without running; warning todos skip warning
comparison only, including for errors. `--run-todo` executes them normally with
warning comparison enabled. `--probe-todo` fails unexpectedly passing todos,
counts failing case todos as TODO, and treats a failing warning todo as a pass:
upstream probes the whole comparison, not just warnings. The switches conflict.
Ignored and version-skipped cases remain skipped. Missing expectations are
comparison failures and follow the same probe rules. Conflicting expectations
and executed cases with malformed nonempty error fixtures fail even in probe mode.

LibSass-specific expectations take precedence. An output/error pair of the same
kind (canonical or LibSass-specific) is conflicting; a LibSass-specific
expectation can override the opposite canonical kind.

Warnings and formatted errors are compared separately, with line endings and
trailing newlines normalized. An error fixture expects failure even if empty; a
nonempty one must have a column-zero `Error:` line. Text before that line is the
expected warnings, and the remainder is the formatted error. If both differ, both
diffs are shown for the same failed case. CSS comparison preserves internal blank
lines, unlike upstream's newline collapsing.

## Results and diagnostics

Exit status is **0** for passing or skipped cases, **1** for failures or
unsupported cases, and **2** for invocation or setup errors. Unsupported metadata
is reported, not silently ignored.

Interactive non-verbose runs display progress and, at completion, average and
maximum per-case duration when available. Verbose mode prints all cases;
redirected non-verbose output shows failures and the final summary. The summary
reports outcome counts, followed by `regular`, `warnings`, `errors`, and elapsed
wall time. The latter three classify selected cases by their implementation-specific
expectations, including skipped and todo cases; they are not failure counts.

Case timings include compiler setup, comparison, and cleanup, but exclude discovery,
worker startup, pipe transfer, and shutdown. Parallel cases are timed independently.
Executed passes, failures, and todos count; unexecuted todos, skips, and unsupported
cases do not. For a started case terminated by a case or protocol timeout, the
parent estimates duration through termination, including watchdog and IPC delay but
not restart. Cases without a result after other worker failures are excluded. Both
average and maximum are `n/a` if no case was timed.

Mismatch tables show expected lines on the left and actual lines on the right.
`-` marks removed expected text, `+` added actual text, and `|` other rows; an
empty line-number field is an absent line, not a numbered blank line. Narrow
terminals use stacked `E` and `A` rows. Control bytes, backslashes, tabs, tildes,
trailing spaces, invalid UTF-8, and Unicode are escaped for alignment; `~` marks
omitted text. The display has bounded width and rows and may use excerpts or
non-minimal alignment. These limits affect presentation, not comparison.

## Metadata and worker isolation

The limited metadata reader supports `:precision`, `:output_style`,
`:start_version`, `:todo`, `:ignore_for`, and `:warning_todo`, not arbitrary YAML
or all Perl runner options. Sequence entries are case-sensitive substring matches;
comments are excluded and common quoted strings work. Quote numeric-leading
sequence strings. As in the Perl runner, `:start_version` is compared numerically
with 3.4; descendants override inherited values without cancelling an ignore.
`:end_version` is explicitly unsupported.

Workers exchange manifests and results over anonymous pipes. Each worker mounts
physical files and owned HRX archives in a VFS to preserve relative imports. The
least-recently-used cache holds at most 64 MiB and 2,048 backings per worker; an
archive counts once, with its member payload bytes counted once. Evicted archives
are reloaded only when their length and 64-bit fingerprint match, and the VFS
checks the full ordered path/type manifest. The fingerprint is not a cryptographic
integrity guarantee. Compiler source copies, registration metadata, parsing
buffers, and the parent's discovery expectations are outside these cache limits.
The inventory rejects colliding paths, symlinks, and reparse points; file and
archive reads are limited to 64 MiB and the inventory to one million paths.

For shared or extracted spec trees, avoid concurrent processes that mutate the
same snapshot. For diagnostic changes, independently compare complete stderr;
not every spec runner applies the same warning and error checks.
