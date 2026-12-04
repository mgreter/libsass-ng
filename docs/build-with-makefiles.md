### Get the sources

```bash
# using git is preferred
git clone https://github.com/sass/libsass.git
# only needed for sassc and/or testsuite
git clone https://github.com/sass/sassc.git libsass/sassc
git clone https://github.com/sass/sass-spec.git libsass/sass-spec
```

### Decide for static or shared library

`libsass` can be built and linked as a `static` or as a `shared` library. The
default is `static`. To change it you can set the `BUILD` environment variable:

```bash
export BUILD="shared"
```

Alternatively you can also define it directly when calling make:

```bash
BUILD="shared" make ...
```

### Compile the library
```bash
make -C libsass -j5
```

### Results can be found in
```bash
$ ls libsass/lib
libsass.a libsass.so
```

### Install onto the system

We recommend to use [autotools to install](build-with-autotools.md) libsass onto the
system, since that brings all the benefits of using libtools as the main install method.
If you still want to install libsass via the makefile, you need to make sure that gnu
`install` utility (or compatible) is installed on your system.

```bash
yum install coreutils # RedHat Linux
emerge -a coreutils # Gentoo Linux
pkgin install coreutils # SmartOS
```

You can set the install location by setting `PREFIX`
```bash
PREFIX="/opt/local" make install
```

### Compling sassc

```bash
# Let build know library location
export SASS_LIBSASS_PATH="`pwd`/libsass"
# Invokes the sassc makefile
make -C libsass -j5 sassc
```

### Run native C/C++ tests

GNU make 4.0 or newer (named `make` or `gmake`), GCC or Clang with a
compatible C++11 library, and coreutils are required. Recipes work with a POSIX
shell or Windows `cmd.exe`; PowerShell can launch make but is not a recipe shell.
On Windows, the default recipe shell is cmd; explicitly setting `SHELL` selects
a different shell. No test framework package is downloaded. From the LibSass
repository root:

```bash
make -j1 test-native                # build the static library and run native tests
make -j4 test-native                # build and run with up to four workers per phase
make -C test list                   # exact suite inventory, without executing tests
make -C test -j4 test_hash_mutation test_public_api_values
make -C test clean                  # remove only test/build/native by default
```

`make test-native` in SassC delegates to this same native aggregate. It does not
run Sass specs, Python/Go tests, benchmarks, or package installers. `make test`
runs native tests followed by the included Sass specs. The native aggregate
discovers every `test/test_*.c` and `test/test_*.cpp`; `plugin_fixture.c`
is a shared-library fixture, not a standalone suite. The C and C++ external
callable tests have separate targets (`test_external_callable_c` and
`test_external_callable`). Both standalone and library-linked JSON tests run;
`test_json_release` retains its intentional release-only implementation checks.
The legacy `test_string_utils` target aliases `test_util_string` without running
it twice if both names are requested.

Each suite is a phony make target, so a second invocation really executes the
tests even when no recompilation is needed. The aggregate first builds all suite
binaries using make's jobserver, then `test/build/native/test-native` (`.exe` on
Windows) launches the executables directly in a separate bounded worker pool.
`NATIVE_TEST_JOBS` sets the worker limit (by default the numeric make `-j` limit,
or one); `NATIVE_TEST_ARGS` passes runner options, for example
`NATIVE_TEST_ARGS="--verbose --filter hash"`. Filtering matches suite names
case-sensitively. Each suite has a 30-second timeout by default; set
`SASS_TEST_TIMEOUT=2` to use two seconds or `SASS_TEST_TIMEOUT=0` to disable it.
An explicit `--timeout` in `NATIVE_TEST_ARGS` takes precedence. The timeout covers
the entire suite, not individual assertions. Timed-out suites fail and remaining
suites continue. After building, invoke the runner directly with `--help` for its
options; it reads `test-native.manifest` beside the executable and does not invoke
make. The manifest records the build configuration and fixture location, so rebuild
it after relocating the checkout or changing configuration. `TEST_BUILD_DIR` selects
an alternative build directory. Interactive output shows a spinner, completed count,
elapsed time, failures and an active suite; redirected output shows failures, skips
and the summary.
On completion, the live line reports wall time per completed suite, including skips.
Use `--verbose` for every suite's captured output. The summary counts suites, not
individual cases. Suite logs are retained under `test/build/native/runner-logs`.
Suites run in private working directories below `test/build/native/run`, with
separate `output.log` files and copied read-only module fixtures. Plugin fixtures
are built once and passed by absolute path. Fully unsupported programs return
77 and are reported as `SUITE SKIP`, not `SUITE PASS`; partial skips remain visible
in verbose output and suite logs. Failures are printed and the overall exit status
remains nonzero. Individual make targets retain their detailed output. Separate,
independently launched make processes or runners must use distinct `TEST_BUILD_DIR`
values and must not concurrently rebuild the same library (use prebuilt archives).
Do not run `clean` concurrently with tests in the same build directory from separate
make processes. In one plain-make invocation, cleanup and other requested goals run
in the order given, while each build retains the requested parallel job limit; for
example, `make -j32 clean test` cleans before rebuilding and testing. The optional
`python test/test_make_clean.py` regression check exercises this ordering in temporary
fixtures; it requires Python and the same GNU make and compiler tools.

The repository-authored, MIT-licensed `test/test.h` and `test/test.hpp` provide
named C and C++ cases, assertion counts, and file/line/expression failure
diagnostics. Existing test functions and parameter tables are registered as
cases rather than hidden behind one legacy-main wrapper. Assertions evaluate
once and remain active with `NDEBUG`. A failed assertion terminates that suite
immediately, including when called from a callback: it never jumps through C++
library frames. Empty suites and assertion-free cases fail, except explicitly
registered C++ platform-conditional cases (`TEST_CASE_SKIP`/`TEST_RUN_SKIP`),
which report a case skip when no supported checks execute. C++ assertion counters
are atomic so joined worker-thread assertions contribute to the active case;
case registration itself remains sequential. `test_harness` checks positive
execution and expected failures, including C and C++ release-mode assertion
controls, failure context, and concurrent C++ assertions.

All 68 C++ suite sources register named cases, alongside the 14 migrated C
suites. Default serial, default four-job and optimized NDEBUG validation each
completed the 84-target native aggregate with 83 passes and one explicit
custom-allocator skip on Windows MinGW. These results do not establish the
allocator-enabled or full MSVC native-suite configurations.

C++ suites register behavior-focused cases with the test-only GCC/Clang
`assert.h` shim keeping assertions active **without undefining `NDEBUG`**, which
would change internal container layouts. `test_json_release` includes its JSON
implementation before the harness shim so the implementation retains its
intentional release-only assertions; its wrapper checks remain named framework
assertions. `DEBUG=1` is propagated to both the library build and tests. Match
all ABI-affecting flags, allocator settings, compiler, runtime and headers when
supplying an external archive:

```bash
make -j4 test LIBSASS_TEST_LIB=/absolute/path/to/libsass.a \
  CC=gcc CXX=g++ LDFLAGS='--coverage' TEST_BUILD_DIR=build/native-coverage
```

An external archive is never rebuilt or modified. `LDFLAGS` must provide its
instrumentation/runtime dependencies (omit `--coverage` for an ordinary archive).
For an instrumented archive, set `GCOV_PREFIX` to an owned absolute output
directory and `GCOV_PREFIX_STRIP` appropriately (2 in this checkout) **before any
executable run**, including diagnostic invocations, to avoid changing its original
coverage counters. Counter placement is the caller's responsibility.
Adjacent `.build-config` metadata, when present, is checked for known `DEBUG` and
`NDEBUG` mismatches; `LIBSASS_TEST_CONFIG` may select another metadata file.
Archives without metadata still require the caller to ensure ABI compatibility.
`CC`, `CXX`, `CPPFLAGS`, `CFLAGS`, `CXXFLAGS`, `LDFLAGS`, `LDLIBS`, `EXTRA_CFLAGS`,
`EXTRA_CXXFLAGS` and `EXTRA_LDFLAGS` are honored. Configuration changes invalidate
test binaries, compiler dependency files track headers, and newer archives cause
relinking. Use matching `EXTRA_CXXFLAGS` for library/test configuration macros;
the root production makefile does not consume `CPPFLAGS`.

GNU linker wrapping is detected automatically. `TEST_WRAP=no` explicitly disables
fault-injection wrapping and reports unsupported paths as skips; use it if your
linker cannot answer the automatic `--version` probe. `TEST_WRAP=yes` requires a
compatible GNU linker. Entropy-provider injection additionally requires libstdc++.
Windows import/write wrapping requires the GNU Windows toolchain.
Static C++ runtimes are selected only for suites whose allocation/exception
probes require them, including when optional wrapping is disabled. Tests requiring
an enabled custom allocator explicitly skip when the platform/configuration
disables it; skips are not evidence that the unsupported failure path was exercised.

On Windows, use a current GNU make shipped with your GCC toolchain; older
UnxUtils GNU make 3.x is unsupported. Make may be launched from cmd, PowerShell,
or a POSIX shell. For example, from PowerShell:

```powershell
$env:PATH = 'C:\Strawberry\c\bin;C:\Program Files\Git\usr\bin;' + $env:PATH
& C:\Strawberry\c\bin\gmake.exe -j4 test
```

The cmd recipes do not require a POSIX shell or `cygpath`. The explicitly selected
POSIX-shell Windows recipes use `cygpath`. The native runner prepends the selected
C++ compiler's directory to each Windows child's runtime search path. This avoids
loading Git's incompatible runtime DLLs; `TEST_RUNTIME_PATH` overrides that
directory for wrapper/custom toolchains.
The deep late-thread teardown regression alone reserves a 64 MiB Windows stack
for its intentional recursive destruction cascade.
Do not force a global static C++ runtime for allocation-wrapping tests: exception
runtime allocations can then be intercepted along with the intended library calls.

With Autotools, configure with `--enable-tests --enable-static`; generated
`make test-native` delegates to the native harness using that configured archive
and a build-tree-specific test directory. `make test-specs` runs the native spec
runner, and `make test` runs both. `make check` retains its existing spec runner
behavior. Native tests do not support cross-compiling without a runnable host target.

### Run the spec test-suite

Initialize the included checkout with `git submodule update --init sass-spec`.
From LibSass or SassC, use `make -j24 test-specs` for the native spec runner or
`make -j24 test` for both native and spec tests. Spec workers follow the numeric
make job limit (one by default); `SASS_SPEC_JOBS` overrides it. Set
`SASS_TEST_TIMEOUT=2` to limit each spec case to two seconds (default 30;
`0` disables the case timeout). Worker startup and incomplete protocol records
retain a separate 30-second deadline. `SASS_SPEC_ARGS` passes runner options,
such as `SASS_SPEC_ARGS="--filter precision --verbose"`; a `--timeout` there
comes later and overrides `SASS_TEST_TIMEOUT`. Known complete-diagnostic mismatches
currently make the full spec run fail; they are not suppressed by the aggregate.

`make test-full` runs todos as ordinary tests; `make test-probe` reports
unexpectedly passing todos. Both use the native runner and accept the same
`SASS_SPEC_PATH`, `SASS_SPEC_JOBS`, `SASS_TEST_TIMEOUT`, and `SASS_SPEC_ARGS`
overrides. The plain-make `test-spec-native` fixture target also accepts
`SASS_TEST_TIMEOUT`. Autotools' `make check` and `test-interactive` retain the
Node.js runner and do not use this variable.

```bash
make -C libsass -j5 test-probe SASS_SPEC_PATH=/absolute/path/to/sass-spec
```
