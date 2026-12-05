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

From the LibSass root, generate the build files, configure a static library, then
build and install it:

```sh
autoreconf --force --install
./configure --enable-static --disable-shared --prefix=/usr/local
make -j32
make -j32 install
```

For shared-library installation, use `--enable-shared` and configure the static
option as appropriate for the platform. Autotools native-test targets require
`--enable-tests`, SassC and Sass spec sources. See [developing.md](developing.md)
for test setup and the available spec runners.

The Makefile workflow is the simplest in-tree build and is the workflow used by
the native test and spec runners described in the development guide.

## Visual Studio / MSVC

The MSVC solution is `win/libsass.sln`. It builds the LibSass project and the
associated `trainer` executable. The library supports Debug/Release and Static/
Shared configurations; the project currently selects v145 for its x86/x64
configurations. Use Visual Studio with the corresponding C++ workload and Windows
SDK, or a Visual Studio Developer Command Prompt:

```powershell
msbuild .\win\libsass.sln /m "/p:Configuration=Release Static" /p:Platform=x64
```

Use `Debug Static`, `Debug Shared`, or `Release Shared` to select other defined
configurations. Build output is placed beneath `win/build/<architecture>/<Debug-or-Release>/<Static-or-Shared>/`.
The solution also includes the trainer project; it is not the standard build for
the native test and Sass spec suites. A standalone shared build has been observed
to fail at link time because the shared MSVC source list omits color translation
units; verify the configuration before relying on it.

`win/native-harness.vcxproj` builds a C or C++ harness self-test (`Harness=c` or
`Harness=cpp`), and `win/native-runners.vcxproj` builds either the spec runner
(`Runner=spec`) or native runner (`Runner=native`). These are runner/helper projects,
not a complete MSVC test-suite orchestrator: the native runner still needs its
manifest and built test suites. Use GNU Make for the normal full test workflow.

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
