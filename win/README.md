# LibSass on Windows

`libsass.sln` builds LibSass and the `trainer` executable. LibSass is a library;
for a command-line compiler, use the separate
[SassC NG](https://github.com/mgreter/sassc-ng) frontend.

## Library configurations

Choose Debug or Release, an architecture, and a library variant:

- **Shared** builds a DLL and its import library, using the dynamic C runtime.
- **Static** builds a static library using the dynamic C runtime (`/MD` or
  `/MDd`).
- **Static MT** builds a static library using the static C runtime (`/MT` or
  `/MTd`).
- **Debug Static MT ASAN** is available for x86 and x64 AddressSanitizer
  consumers; it has separate outputs and is not included in package staging.

Outputs are under `libsass\build\<arch>\<Debug-or-Release>\<variant>`;
x86 uses the `Win32` project platform. Use a matching architecture, runtime,
and compatible toolset when linking a consumer. To stage headers and selected
library configurations for an independent consumer, use the `StagePackage`
target in `libsass.vcxproj`.

## GitHub Windows compiler cache

The Windows CI job opts into ccache for the v143 Release x64 static and shared
builds, with a 512 MB per-cache limit. It invokes the compiler per source file
using MSBuild's `UseMultiToolTask` with two workers. `UseCompilerCache=true`
selects `/Z7` instead of a compiler PDB; linker PDB generation remains enabled.
Normal Visual Studio builds are unchanged. Cache snapshots are repository-scoped
and may consume more than the per-cache limit in GitHub's aggregate quota.

## Tools and tests

The solution also includes projects for the native spec runner, native test
runner, HRX utility, C and C++ harness checks, and a selectable standalone
native test. They are not a complete native suite build or manifest; consult
the testing guide before relying on solution-wide configuration mappings.
The legacy `train.bat` is not a current MSVC PGO workflow.

Use Visual Studio 2026 with the C++ desktop workload and Windows SDK for the
current x86 and x64 toolset. See the [build guide](../docs/build.md) for
configuration and package staging commands, and the [development guide](../docs/developing.md)
for test selection and platform-specific limitations.
