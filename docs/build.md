# Building LibSass

LibSass is a C++ library with a C API. The SassC command-line interface is
maintained in a separate checkout.

## Requirements and source layout

The primary in-tree workflow uses GNU Make 4.0 or newer and a C++11-capable C/C++
compiler. Git is optional, but is used to set the library version when available.
The default source tree expects SassC next to LibSass:

```text
libsass/
├── Makefile
├── include/
├── src/
└── sassc/
```

The Makefile builds LibSass as a static library by default. From the LibSass root:

```sh
make -j32
```

The resulting static archive is `lib/libsass.a`. Select a shared library instead:

```sh
make -j32 BUILD=shared
```

This produces `lib/libsass.so` on Linux and `lib/libsass.dylib` on macOS. Windows
GNU/MinGW builds produce `lib/libsass.dll`. The `static` and `shared` targets can
also be named explicitly. Debug variants are available as `debug-static` and
`debug-shared`; `DEBUG=1` selects the matching debug build for the default target.

```sh
make -j32 debug-static
make -j32 DEBUG=1
```

Do not build different configurations concurrently in the same source tree. The
Makefile records compiler flags and build mode in `.build-config` and rebuilds
objects when its configuration changes.

## Compiler and linker options

The Makefile uses `CC`, `CXX`, `CFLAGS`, `CXXFLAGS`, and `LDFLAGS`. To append
platform- or project-specific flags, use `EXTRA_CFLAGS`, `EXTRA_CXXFLAGS`, and
`EXTRA_LDFLAGS`. For example:

```sh
make -j32 CXX=clang++ EXTRA_CXXFLAGS='-Wextra'
```

The default C++ standard is C++11 and can be overridden with `LIBSASS_CPPSTD` if
the compiler supports the selected standard. Static-link options are controlled by
`STATIC_ALL`, `STATIC_LIBGCC`, and `STATIC_LIBSTDCPP`; defaults vary by platform.
For source archives without Git metadata, set `LIBSASS_VERSION` when building if
you need a version string other than the fallback.

## Install

Install the library and public headers under `/usr/local` by default:

```sh
make -j32 install
```

Set `PREFIX` for another prefix and `DESTDIR` to stage package files:

```sh
make -j32 PREFIX=/usr DESTDIR="$PWD/stage" install
```

The install target follows the selected static/shared build. To build SassC as part
of the LibSass Makefile workflow, use the adjacent `sassc` checkout and the `sassc`
target. SassC is a separate project; see its [README](https://github.com/mgreter/sassc-ng).

## CMake and Ninja

CMake 3.15 or newer, Ninja, and a C++11-capable compiler provide an independent,
out-of-tree build. For example, from the LibSass root:

```sh
cmake -S . -B build/cmake-static -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/path/to/prefix
cmake --build build/cmake-static --parallel 4
cmake --install build/cmake-static
```

The `libsass` target is static by default. Configure a separate build directory
with `-DBUILD_SHARED_LIBS=ON` for a shared library. On Windows the install places
the DLL in `bin` and the import library in `lib`; deploy the DLL where the
consumer's loader can find it. CMake does not bundle compiler runtimes. Match
MSVC runtime settings between a static library and its consumers. For example,
configure both builds with `-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded` for
Release `/MT`, or `-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL` for `/MD`.
Use `MultiThreadedDebug` or `MultiThreadedDebugDLL` for the matching Debug CRT.
The exported target does not encode the chosen static CRT; select the correct
library and runtime explicitly in the consumer.

The install includes the public headers and a relocatable CMake config package.
A consumer project should enable C++ as well as C, including when its own sources
are C, so CMake can select the C++ linker for the static library:

```cmake
project(consumer LANGUAGES C CXX)
find_package(LibSass CONFIG REQUIRED)
target_link_libraries(consumer PRIVATE LibSass::LibSass)
```

Set `CMAKE_PREFIX_PATH` to the installation prefix when configuring the consumer.
The same `LibSass::LibSass` alias works with `add_subdirectory()`; the target
propagates public includes and required link dependencies. The `LIBSASS_VERSION`
CMake cache setting overrides the string returned by `libsass_version()`; otherwise
Git describe or `VERSION` is used. Because these strings can be Git hashes, the
package rejects versioned `find_package` requests by default. Packagers can set
`LIBSASS_PACKAGE_VERSION` to a numeric version (up to four components), enabling
exact-version requests; this does not change `libsass_version()`.

`-DLIBSASS_BUILD_TOOLS=ON` also builds `hrx-util` and `test-specs`; `ctest
--test-dir build/cmake-static --output-on-failure` runs the spec runner's fixture
self-test. The `--test-dir` option requires CTest 3.20 or newer; with earlier
versions, run `ctest --output-on-failure` from the build directory instead.
The tools are not installed. The CMake package does not currently install a
pkg-config file; Autotools does. CMake can also build the native-test aggregate
and plugin fixtures with `LIBSASS_BUILD_NATIVE_TESTS=ON`, subject to the skips
and static-library requirement in the [native-test guide](developing.md#cmake-native-tests).
CMake does not build SassC; use the spec runner directly for the full spec suite.
The MSVC projects build selected native tests, not the complete aggregate.

## GNU Make on Windows

A GNU Make build is possible with a MinGW-compatible compiler toolchain and the
Windows Makefile recipes. Use GNU Make 4.0 or newer, a C++11-capable compiler, and
an environment with the required resource compiler and shell utilities. The
Makefiles recognize native Windows `cmd.exe` and MinGW/Cygwin environments, but
path handling and utilities depend on the chosen environment. For a Windows
Visual C++ build, use the MSVC workflow below.

## Autotools

The repository also has a current `configure.ac` and `GNUmakefile.am`. Autotools is
an available alternative, particularly for building/installing a system library.
It requires Autoconf 2.71 or newer, Automake, Libtool, and a C/C++ toolchain.

Generate the build files in the source checkout, then use an out-of-tree build
and an absolute installation prefix:

```sh
cd /path/to/libsass
autoreconf --force --install
mkdir -p build/autotools-static
cd build/autotools-static
../../configure --enable-static --disable-shared --prefix=/absolute/install/prefix
make -j32
make -j32 install
```

For a shared-only installation use a separate build directory with
`--enable-shared --disable-static`; both libraries can also be enabled. For a
static library, link consumers with the C++ driver and the dependencies reported
by `pkg-config --static --libs libsass`; use `pkg-config --cflags libsass` when
compiling. Set `PKG_CONFIG_PATH` to the installation's `lib/pkgconfig` directory.
The private metadata includes detected thread and dynamic-loader libraries (for
example `-pthread` on FreeBSD and `-ldl` on older glibc systems). A plain
`pkg-config --libs libsass` deliberately omits these private static dependencies.
Autotools probes both thread creation and the actual stack-query APIs. FreeBSD
libc provides some pthread stubs, but not the `pthread_attr_getstack` implementation
used by LibSass, so linking other pthread symbols alone is not sufficient. The detected compiler flags
are used for LibSass, the tools, and native tests; `PTHREAD_CFLAGS` and
`PTHREAD_LIBS` can override detection for unusual toolchains. With
`--enable-tests`, `make -j32 test-autotools-threads` exercises preferred flags,
library fallback, user overrides, and unavailable APIs through isolated configure
probes; `make -j32 check` includes this check.

Validate a static installation (including one containing both library variants)
without relying on Libtool's build-tree dependency tracking:

```sh
sh test/test_autotools_install.sh /absolute/install/prefix build/installed-test sassc
```

This compiles a C API consumer with the C compiler, links the installed archive
with the C++ driver and pkg-config's private dependencies, and performs a Sass
compilation. The optional final argument also builds and runs SassC using the
same metadata. `CC`, `CXX`, `PKG_CONFIG`, and the usual compiler/linker flags are
honored. SassC's Autotools configure also reads private installed dependencies
and verifies a full compiler link, rather than only linking `libsass_version`.

On Windows put the installed DLL on the runtime PATH when using the shared
library. Autotools native-test targets require `--enable-tests`, a static library,
SassC and Sass spec sources. See [developing.md](developing.md) for test setup.

The Makefile workflow is the simplest in-tree build and is the workflow used by
the native test and spec runners described in the development guide.

## Visual Studio / MSVC

The MSVC solution is `win/libsass.sln`. It builds the LibSass project and the
associated `trainer` executable. Use Visual Studio with the corresponding C++
workload and Windows SDK, or a Visual Studio Developer Command Prompt:

```powershell
msbuild .\win\libsass.sln /m:1 "/p:Configuration=Release Static" /p:Platform=x64
```

The library configurations are `Debug Shared`, `Release Shared`, `Debug Static`,
`Release Static`, `Debug Static MT`, and `Release Static MT`. Shared and Static
use the dynamic CRT (`/MDd` for Debug and `/MD` for Release); Static MT uses the
static CRT (`/MTd` and `/MT`). Match the consumer's CRT to its static library.
The project platforms are `Win32`, `x64`, `arm`, and `arm64`; the solution calls
Win32 `x86`. ARM toolsets must be installed separately where supported. LibSass
build output is rooted at
`build\<arch>\<Debug-or-Release>\<Shared|Static|StaticMT>\<PlatformToolset>\<VCToolsVersion>`,
where Win32 uses `x86`. Separating compiler versions prevents an incremental
consumer build from linking a library produced by a different MSVC toolset.

For ASAN-instrumented Debug `/MTd` consumers, the library also provides
`Debug Static MT ASAN` for project platforms `Win32` and `x64` only. Its output
is `build\<x86|x64>\Debug\StaticMTASAN\<PlatformToolset>\<VCToolsVersion>\libsass.lib`,
with intermediates under that directory's `libsass\` subdirectory, separate from
ordinary Static MT. The consuming executable must also enable MSVC AddressSanitizer
and deploy its runtime. This configuration is not accepted by `StagePackage`,
avoiding collisions with the ordinary `StaticMT` package library.

### Staging an MSVC package

The library project's `StagePackage` target builds the selected configuration and
adds it to an **absolute** `PackageRoot`. Run it once per desired architecture
and configuration; it leaves other staged files in place. For example, from the
LibSass root in Developer PowerShell:

```powershell
$package = Join-Path (Get-Location) 'package'
msbuild .\win\libsass.vcxproj /t:StagePackage /m:1 /p:Platform=x64 "/p:Configuration=Release Shared" "/p:PackageRoot=$package"
msbuild .\win\libsass.vcxproj /t:StagePackage /m:1 /p:Platform=x64 "/p:Configuration=Release Static" "/p:PackageRoot=$package"
msbuild .\win\libsass.vcxproj /t:StagePackage /m:1 /p:Platform=x64 "/p:Configuration=Release Static MT" "/p:PackageRoot=$package"
```

The package contains the public headers under `include\`, libraries under
`lib\<x86|x64|arm|arm64>\<Debug|Release>\<Shared|StaticMD|StaticMT>\libsass.lib`,
and each shared DLL under `bin\<arch>\<Debug|Release>\libsass.dll`. The `Static`
build directory is staged as `StaticMD`; the shared `.lib` is an import library.
A shared consumer must deploy the corresponding DLL alongside its executable or
otherwise make it available to the Windows loader. `StagePackage` does not remove
stale package files; use a fresh staging directory when assembling a release.
The staged binaries require a compatible MSVC toolset and, for `/MD` and `/MDd`,
the matching runtime deployment. The target uses the project's standard output
and import-library names; custom linker output names are not supported.

The solution also exposes MSVC projects for the native and spec runners, HRX
utility, harness self-tests, and a selectable standalone native test. See
[MSVC projects](developing.md#msvc-projects) for configuration selection and
limitations; they do not build the full suite or its native-runner manifest.
Use GNU Make for the normal full test workflow.

For a benchmark-trained MSVC SassC executable, use SassC's
`win\pgo-benchmark.ps1` from a Developer PowerShell after installing the
[framework benchmark dependencies](../bench/README.md). From the SassC checkout:

```powershell
.\win\pgo-benchmark.ps1 -Platform x64 -Runs 1
```

The script builds an instrumented executable, runs the benchmark, and links a
separate optimized executable. It prints its output directory; ordinary Release
builds remain non-PGO. The standalone LibSass project's PGO switches are disabled;
`win/train.bat` is not this workflow. The Makefile's `LIBSASS_GPO=generate`
and `LIBSASS_GPO=use` options are separate GCC-style compiler-flag hooks.

## Clean targets

```sh
make -j32 clean       # remove LibSass build artifacts
make -j32 clean-all   # also ask the adjacent SassC checkout to clean
```

`clean-all` affects the adjacent SassC tree, so use `clean` if only LibSass build
artifacts should be removed.
