# Developing and Testing LibSass

The main development workflow in this checkout is GNU Make plus the native C/C++
test runner. The spec runner is a separate executable that runs Sass spec case
folders and HRX archives. SassC's CLI tests and the framework benchmark live in the
sibling `sassc` and `bench` directories, respectively.

## Prerequisites

For the Make-based native test and spec runners, install:

- GNU Make 4.0 or newer.
- A C/C++ toolchain with C++11 support and a linker supported by the test suites.
- Git, if the build should derive a version string from repository metadata.
- A Sass spec checkout for spec runs. The Makefile defaults `SASS_SPEC_PATH` to
  `sass-spec`; set it explicitly when the checkout is elsewhere.

Native tests and the native Sass spec runner need no Ruby or npm. The optional
Autotools interactive target invokes the Sass spec npm runner and needs its
dependencies.

## GitHub Actions

`build-and-test.yml` runs native tests, spec-runner fixtures and the pinned Sass
spec submodule on Linux x64 and ARM64, macOS ARM64 and Intel, and FreeBSD x64
in a VM. Separate Ubuntu 20.04 container jobs on Linux x64 run the same suites
with GCC 9 and Clang 10, using distinct compiler caches. Additional Linux x64
jobs use GCC 4.8 and Clang 3.3 with Ubuntu 14.04's libstdc++ 4.8 and a
separately built GNU Make 4.1; these legacy jobs do not use ccache. They first
run focused compatibility-shim tests before building the native suites, so shim
regressions remain visible even if the full library cannot build. These older
Ubuntu images are past standard support and are compatibility checks, not
supported deployment images. The compiler jobs do not by themselves establish
that these versions are supported unless their suites pass. macOS and FreeBSD
disable GNU linker wrapping, so wrap-dependent suites are skipped. Linux x64 also
runs the opt-in CMake/Ninja native aggregate and checks Autotools static and
shared installs with SassC consumers. Linux x64 and FreeBSD x64 run the
Autotools thread-detection regression and installed static C API and SassC
consumer checks. FreeBSD also configures and builds SassC against the static
installation with pkg-config disabled and verifies its thread-link fallback.
macOS ARM64 and FreeBSD x64 build static libraries and run spec-runner fixtures
with CMake/Ninja and Autotools. The macOS checks and the FreeBSD CMake check do
not cover installed consumers. Windows x64 tests the
MSVC development build and a staged shared library consumer;
Windows ARM64 builds and runs SassC CLI tests, not the native suite. The ARM64
job uses Visual Studio 2026 and is not compiler-cached. The cross-repository
checks use SassC's `libsass-ng-dez-26` branch; SassC's own workflow checks out the
same branch of LibSass. Changes requiring both repositories may need their
counterpart pushed before CI can pass.

The Linux and macOS build jobs use ccache with separate architecture keys and a
256 MB limit per cache. CMake/Ninja uses compiler launchers while retaining the
selected GCC or Clang compiler. The Linux x64 and macOS ARM64 Autotools checks
use compiler-name wrappers, so configure still selects GCC or Clang. Each of
these build-system steps resets and prints its own hit/miss statistics, including
on failure; the action's post-job statistics cover only calls since the last
reset. Autotools statistics include configure probes and both library and
consumer builds where applicable. A hit can come from an earlier step in the
same job as well as a restored cache, so it is not by itself a cross-run timing
measurement. Native C++ tests and the spec runner compile separately from
linking, but links and some helper builds cannot be cached.

The build systems share each job's cache and compete for its 256 MB capacity;
different flags and paths can reduce reuse or evict entries. Compare cold and
warm hosted timings and step statistics before assuming a speedup or adjusting
the limit. GitHub caches are repository-scoped, so SassC and LibSass do not share
entries; timestamped snapshots also mean aggregate GitHub cache usage can
exceed the per-cache limit. Compiler identity is checked by binary content.
FreeBSD's VM build-system checks remain uncached.

`analysis.yml` runs CodeQL on a Linux static-library build and uploads GCC/gcovr
line and branch coverage artifacts for native tests, spec-runner fixtures and the
pinned Sass spec suite, filtered to LibSass `.cpp` sources. This is not a coverage
gate and excludes unrun or unsupported tests, headers, and other source types.
These analysis jobs do not use the compiler cache: CodeQL needs to observe
compilation, and coverage builds have separate instrumentation requirements.
CodeQL results require GitHub code scanning to be available and configured for
the repository. Both workflows run on pushes, pull requests, and manual dispatch.
Weekly schedules become active only when these workflow files are present on the
repository's default branch; they run against that branch, not this development
branch. Hosted results must be checked separately from local builds.

## Native C/C++ tests

From the LibSass root, build and run the native test suites:

```sh
make -j32 test-native
```

This builds LibSass as needed, builds the native test executables and runner, then
runs the suites in isolated build directories. The runner's default is one worker;
`make -j32` propagates a job count to the runner, up to its supported maximum of
256. Per-suite timeout defaults to 30 seconds; set `SASS_TEST_TIMEOUT=0` to disable
it or provide another number of seconds.

The native runner supports suite-name substring filters and verbose suite output.
Use its actual supported options through `NATIVE_TEST_ARGS`:

```sh
make -j32 test-native NATIVE_TEST_ARGS='--filter math'
make -j32 test-native NATIVE_TEST_ARGS='--filter test_math_pow --verbose'
make -j32 test-native NATIVE_TEST_ARGS='--help'
```

Filters are case-sensitive substrings of suite names. `--help` and `--verbose` are
runner options; there is no `--list` option. To build without running, invoke the
test build target directly:

```sh
make -j32 -C test build-suites
```

`test-native` does not run the Sass spec suite or the SassC Python tests. The test
runner writes case logs and working directories beneath `test/build/native` by
default. Use `TEST_BUILD_DIR` if a separate output directory is needed. The test
Makefile uses linker wrapping where supported; suites that require unavailable
linker features may be omitted or reported as skips. `TEST_WRAP=auto` probes the
linker, and `TEST_WRAP=no` disables wrapping explicitly.

### CMake native tests

For a separate static CMake build, configure and build the aggregate explicitly:

```sh
cmake -S . -B build/cmake-native -G Ninja -DCMAKE_BUILD_TYPE=Release -DLIBSASS_BUILD_NATIVE_TESTS=ON
cmake --build build/cmake-native --target native-test-suites --parallel 4
ctest --test-dir build/cmake-native -R '^native-tests$' --output-on-failure
```

CTest 3.20 or newer supports `--test-dir`; otherwise run CTest in the build
directory. Multi-configuration generators require `--config Release` for the
build and `-C Release` for CTest. `BUILD_TESTING` must be on, and shared LibSass
builds are rejected because many tests use internal C++ symbols. CMake discovers
`test_*.c` and `test_*.cpp` like GNU Make, builds both harness controls, plugin
fixtures and the native runner, and registers one aggregate CTest test. CTest does
not build executables: build `native-test-suites` (or `test-native`, which depends
on the complete inventory) first. A normal default build also includes the tests.
When using `add_subdirectory()`, the parent must enable testing at its top level
(e.g. `include(CTest)` with `BUILD_TESTING=ON`) for root-level CTest discovery.

The runner copies module fixtures into each suite's working directory and writes
logs under `native/<configuration>` in the build directory. Tests also read
source files and spec-runner fixtures via `__FILE__`, so those must remain readable;
the source tree need not be writable for an out-of-tree build. On POSIX, the
release-queue teardown test requests a 64 MiB pthread stack; failure to create a
thread with that stack fails the test rather than silently dropping the check.
Invoke `test-native` directly for `--filter`, `--jobs`, `--timeout` and `--verbose`;
do not run two aggregates concurrently in the same configuration directory.

This CMake configuration deliberately uses `TEST_WRAP=no`: the JSON library
allocation-wrapping suite and other linker-wrapping-dependent checks are skipped,
even on capable GNU linkers. In particular, GNU Windows write-fault injection,
VFS/realloc wrapping and libstdc++ entropy-failure injection are not enabled.
Other skips depend on platform, runtime and allocator; consult the runner summary
and individual logs, including per-case skips. For example, MSVC's dynamic CRT can
prevent interception of some allocation sweeps. The aggregate does not run the
full Sass spec suite or SassC tests. Use GNU Make for its linker-wrapping coverage.

## Sass spec runner

The LibSass spec runner is `bin/test-specs`. It reads HRX archives and case
folders from the spec root. For comparison rules, metadata, worker isolation and
exit statuses, see the [spec runner reference](spec-runner.md). Build and run
the current suite:

```sh
make -j32 test-specs SASS_SPEC_PATH=/absolute/path/to/sass-spec
```

Run a specific directory, archive, or case-name filter:

```sh
make -j32 test-specs SASS_SPEC_PATH=/absolute/path/to/sass-spec \
  SASS_SPEC_ARGS='core_functions/color/alpha.hrx'

make -j32 test-specs SASS_SPEC_PATH=/absolute/path/to/sass-spec \
  SASS_SPEC_ARGS='--filter=alpha core_functions/color'
```

Paths are relative to the spec root and can name directories or HRX archives.
Filters are case-sensitive. `SASS_SPEC_ARGS` passes runner options and selected
paths through to `test-specs`; check `bin/test-specs --help` for the current full
option list. The runner accepts `--jobs`/`-j` (1–256), `--timeout` (seconds per
case; 0 disables case timeout), `--protocol-timeout` (positive seconds for worker
inactivity), `--root`, `--filter`, `--verbose`, `--run-todo`, and `--probe-todo`.

Run todos normally, or probe expected failures for cases that may now pass:

```sh
make -j32 test-full SASS_SPEC_PATH=/absolute/path/to/sass-spec
make -j32 test-probe SASS_SPEC_PATH=/absolute/path/to/sass-spec \
  SASS_SPEC_ARGS='--filter=precision'
```

`test-full` adds `--run-todo`; `test-probe` adds `--probe-todo`. They are separate
from the default suite and from `test-native`. The `test` aggregate runs
`test-native` first and `test-specs` second:

```sh
make -j32 test SASS_SPEC_PATH=/absolute/path/to/sass-spec
```

The standalone fixture runner target exercises the native runner against the
small checked-in test fixture tree:

```sh
make -j32 test-spec-native
```

Do not run multiple spec processes against the same extracted or mutable spec
snapshot. For diagnosis of changed diagnostics, compare complete stderr as well as
the runner's pass/fail result.

## SassC and Sass spec integration

The LibSass Makefile's `sassc` target builds SassC from the adjacent `sassc`
checkout against this LibSass tree. To check the CLI, build SassC and run its
stream tests from the SassC checkout:

```sh
make -j32 sassc
python sassc/tests/test_stdout.py sassc/bin/sassc
```

On Windows, use the built `sassc.exe` and Python 3. SassC's test script checks
stdout/output-file equality, stdin compilation, UTF-8/UTF-16 input handling, and
malformed UTF-16 errors. LibSass's own native test target does not run this suite.

## Autotools tests

Autotools support is available through the repository's `configure.ac` and
`GNUmakefile.am`. Enabling its test targets requires the SassC sources and the
LibSass-owned Sass spec checkout. For an out-of-tree build:

```sh
cd /path/to/libsass
autoreconf --force --install
mkdir -p build/autotools-test
cd build/autotools-test
../../configure --enable-tests --enable-static \
  --with-sassc-dir=/absolute/path/to/libsass/sassc \
  --with-sass-spec-dir=/absolute/path/to/libsass/sass-spec
make -j32 test-native
make -j32 test-specs
```

The native target builds against the configured static LibSass archive. The
`test-specs` target uses the native spec runner, and `make -j32 check` runs native
tests followed by those specs. `make -j32 test-interactive` uses the Sass spec
npm runner; install that checkout's dependencies before using it.

## MSVC projects

`win/libsass.sln` includes the spec and native runners, HRX utility, C and C++
harness self-tests, and a selectable `native-test` project alongside LibSass and
its trainer. These helpers support x86 and x64 Debug/Release and can be built
individually. They are not selected for solution-wide x86/x64 builds; the ARM
solution configurations currently map them to x64 and select them for build.
The helper projects compile their own LibSass sources; the solution's
Static/Shared choice does not select the library configuration used by them.

From a Visual Studio Developer Command Prompt, build the native orchestrator and
its harness controls, then run the C harness through the orchestrator:

```cmd
msbuild win\native-runners.vcxproj /p:Runner=native /p:Configuration=Release /p:Platform=x64
msbuild win\native-harness.vcxproj /p:Harness=c /p:Configuration=Release /p:Platform=x64
msbuild win\native-harness.vcxproj /p:Harness=cpp /p:Configuration=Release /p:Platform=x64
win\build\runners\x64\Release\test-native.exe --verbose "%CD%\win\build\runners\x64\Release" "%CD%\test\module-comment-fixtures" no .exe - - dll test_harness
```

The `native-test` project defaults to `test_public_api_hrx.c`. To build another
standalone test from a Visual Studio Developer Command Prompt, select its source
name with MSBuild (the output is in `win\build\runners\x64\Release`):

```cmd
msbuild win\native-test.vcxproj /p:Configuration=Release /p:Platform=x64 /p:TestSource=test_calc_names.cpp
```

Run the resulting executable separately. Tests requiring fixture DLLs, special
working directories, or GNU linker wrapping are not automatically configured.
The projects do not build the complete suite inventory or produce the native
runner's manifest. GNU Make remains the supported integrated runner workflow.
The MSVC PGO switches in the library project are commented out; its historical
training batch file is not a current PGO workflow.

## Benchmark and profile-guided builds

See the [framework benchmark guide](../bench/README.md) for the synthetic Sass
compilation workload, pinned dependencies, invocation examples, and measurement
caveats. It needs Node.js 20.19 or newer and does not replace the Sass spec suite.

The LibSass Makefile exposes GCC-style PGO flags with `LIBSASS_GPO=generate` and
`LIBSASS_GPO=use`. They are compiler hooks, not an automatic training workflow:
build the compiler/library with the generate phase, run a representative workload
with the matching compiler, then rebuild with the use phase. Only use this with a
toolchain that supports those flags, and keep the build configuration and profile
data consistent between phases. The benchmark can provide a repeatable workload;
its README explains what its results do and do not measure. For the automated
benchmark-trained MSVC SassC build, see [Building LibSass](build.md#visual-studio--msvc).
