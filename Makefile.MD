# LibSass Makefile build guide

Run these commands from `libsass/`.

## Primary builds

```sh
make -j16                 # optimized static library; default
make -j16 static          # lib/libsass.a
make -j16 shared          # lib/libsass.so/.dylib/.dll
make -j16 debug-static
make -j16 debug-shared
make -j16 debug           # alias for debug-static
```

Release defaults use `-g -O2`. Debug targets remove O2 and define `DEBUG`.
Generated dependency files rebuild objects when included headers change.
A `.build-config` fingerprint rebuilds all objects when compilers, flags,
linker flags, or `BUILD` change.

On Windows, the default library build supports `cmd.exe` directly:

```bat
gmake -j24
```

This path requires GNU make 4.0 or newer (for verbatim configuration-file
writing), GCC/binutils and the existing GNU file utilities such as `rm` on PATH.
It does not require a POSIX shell. Windows defaults select `gcc` and `g++`
instead of toolchain-specific built-in make compiler paths. Explicit `CC`, `CXX`
and `SHELL` settings remain supported; a POSIX `SHELL` retains POSIX recipes.
The native test runner also supports cmd recipes directly. Invoke `gmake -j24 test`
from cmd, PowerShell or a POSIX shell; see
[the native test guide](docs/build-with-makefiles.md#run-native-cc-tests) for
requirements and explicit recipe-shell selection. Current GNU make works under
either executable name, `make` or `gmake`; legacy GNU make 3.x is rejected.

## Flags and profiles

Prefer the extension variables:

```sh
make -j16 EXTRA_CFLAGS='...' EXTRA_CXXFLAGS='...' EXTRA_LDFLAGS='...'
```

Direct overrides are supported:

```sh
make -j16 CXXFLAGS=-O3
```

Required include paths, C++ standard, version definitions, PIC, and platform
flags are still appended. `EXTRA_*` is preferable when the default flags
should be retained.

Useful variables:

| Variable | Default | Purpose |
| --- | --- | --- |
| `BUILD` | `static` | Select static or shared output |
| `LIBSASS_CPPSTD` | `c++11` | C++ language standard |
| `LIBSASS_GPO` | empty | Set to `generate` or `use` for PGO |
| `SASS_LIBSASS_PATH` | current directory | Source/include/library root |
| `PREFIX` | `/usr/local` | Installation prefix |
| `DESTDIR` | empty | Packaging/staging root |

PGO uses compiler-driver flags compatible with GCC and Clang:

```sh
make clean
make -j16 LIBSASS_GPO=generate
# Run representative SassC/spec workloads to generate profiles.
make clean
make -j16 LIBSASS_GPO=use
```

The Makefile uses `git describe` for `LIBSASS_VERSION` when possible.

## SassC and specs

From this repository in the outer checkout, pass explicit paths:

```sh
make -j16 SASS_SASSC_PATH=../plugins/sassc sassc
make -j16 SASS_SPEC_PATH=../t/sass-spec \
  SASS_SASSC_PATH=../plugins/sassc test_build
```

`make -j4 test` (also named `test-native`) runs only native C/C++ suites,
including C99 public API tests, and builds the static library as needed. It does
not require SassC, a Sass spec checkout, npm, or a framework download.
`make -C test list` prints the discovered suite inventory. See
[the native test guide](docs/build-with-makefiles.md#run-native-cc-tests) for
parallel execution, release assertions, external archives, flags and skips.

Available opt-in spec targets:

- `test_build`: active LibSass cases
- `test_full`: also run todos
- `test_probe`: probe todo behavior

Only these spec targets invoke SassC and the TypeScript Sass-spec runner.

## Install and inspect

```sh
make install
make install-static
make install-shared
make install-headers
make DESTDIR=/tmp/pkg PREFIX=/usr install
make lib-file
make lib-opts
```

Both static and shared installation include public headers. The static archive
is recreated rather than incrementally updated, preventing stale members when
the source list changes.

## Cleanup

```sh
make clean
make clean-all SASS_SASSC_PATH=../plugins/sassc
```

`clean` removes libraries, objects, dependency files, precompiled headers, and
the build-configuration fingerprint. It leaves the `lib` directory in place,
preserving other files stored there; it does not create that directory if absent.
Failures to remove build outputs are reported rather than ignored.
`clean-all` also cleans SassC without re-entering LibSass cleanup recursively.

## Additional test Makefile

Run focused C/C++ tests from `test/`:

```sh
make test
make test_shared_ptr
make test_memory_allocator
make test_units
make test_public_api_values test_public_api_compiler test_public_api_color
make test_public_api_options test_public_api_callbacks test_public_api_lifecycle
make test_json_tree test_runtime_helpers test_plugin_loading
make test_ast_value_operations test_ast_selector_operations
make test_diagnostic_visitors test_builtin_function_edges test_compiler_edge_errors
make test_parser_eval_reachability test_builtin_reachability
make test_visitor_reachability test_public_api_failures
make test_eval_public_reachability test_parser_public_reachability
make test_selector_public_reachability test_internal_public_reachability
make test_api_public_reachability test_runtime_public_reachability
make test_eval_995 test_parser_995 test_ast_995 test_api_995
make test_runtime_995 test_hash_seed_zero test_hash_entropy_failure
```

`make test` runs the shared-pointer, memory-allocator, compiled utility,
public C API, JSON tree, AST, diagnostic, compiler-edge, and runtime tests.
The C API tests are compiled as C99 and linked against the static library.
They include option parsing and custom option callbacks, importer/function
ownership, compiler lifecycle, and error trace access.
`test_json_tree` checks JSON parsing,
Unicode validation, serialization, tree ownership, and integrity diagnostics
through the library; `test_json` separately injects allocation failures by
compiling the JSON implementation into its harness. The aggregate's
`test_json_library` reuses those failure and ownership sweeps against the actual
static library using GNU linker `--wrap` support, so production allocation-error
handlers are exercised without recompiling JSON. Apple's linker lacks this
facility; that target explicitly reports a skip there. Both modes assert that
allocation failures occurred and that subsequent successful operations recover.
The AST suites exercise value and selector operations directly; the diagnostic
and built-in suites check internal helper behavior as well as compiler output.
`test_builtin_internal_states` covers callable/calculation metadata and guarded
missing associations. `test_public_api_callback_exceptions` checks C++ exceptions
raised by public callbacks, including subsequent compiler recovery.
The public-reachability suites add module configuration, C99 parser diagnostics,
selector extension/unification, and internal AST/environment/visitor cases.
`test_parser_995` adds C99 public compiler cases for Sass/SCSS scanner boundaries,
comments, declarations, media queries and namespaced calls.
`test_eval_995` checks interpolant evaluation and forwarded-module lookup and
configuration, including exact CSS, primary errors and complete warnings.
`test_ast_995` adds child insertion/reuse, root selector weaving and NaN formatting.
`test_api_995` checks diagnostic-allocation failures, importer ownership, gamut
mapping and split-allocation cleanup. GNU Windows builds link its runtime
statically and wrap writes to inject real output failures and exercise secondary
formatting allocation failures; other builds explicitly skip those injections.
The target also runs `--pwd-only` separately to verify working-directory
allocation cleanup and exact recovery without changing the host CWD. Allocation
growth depends on the caller's path length; coverage runs additionally use an
owned working directory at a standard-string capacity boundary. Unsupported
runtime interception and allocation-free paths explicitly report skips.
`test_api_public_reachability` sweeps real public compiler allocation failures,
checks importer ownership and recovery, and uses GNU `realloc` wrapping to verify
error-JSON fallback/recovery. That last case explicitly skips without linker
wrapping support; the ordinary compiler failure sweeps still run.
`test_runtime_helpers` checks terminal formatting, source positions, source-map
composition, interpolated diagnostic lines, scanner failures and utility helpers.
`test_runtime_public_reachability` adds malformed JSON/Unicode, quoted scanner
errors, relative paths and Windows console/sparse-file/plugin-filename cases.
Windows tests use inactive, process-local console handles and owned temporary
files; unavailable console or filesystem facilities report explicit skips.
`test_runtime_995` checks deprecation identifiers, malformed UTF-8 and missing
JSON strings, and source-map missing-remapping/illegal-line errors with subsequent
exact-output recovery. With GNU Windows import wrapping it also checks short
reads and unavailable working directories, verifying exact errors, freed buffers,
closed file handles and successful subsequent reads. Other builds explicitly skip
those injected Windows failures.
`test_hash_seed_zero` runs separately so hash initialization cannot happen before
its zero environment seed is set; it verifies the documented default and reset.
`test_hash_entropy_failure` uses GNU libstdc++ symbol wrapping to throw from the
entropy provider and verifies nonzero fallback, cached reuse and explicit seed
reset. Unsupported standard libraries/linkers explicitly skip that injection.
`test_plugin_loading` builds C shared-library fixtures in
`test/build/native/plugin-fixtures` and checks null/incompatible version rejection,
initialization, missing version exports, missing libraries and invalid Windows
UTF-8 paths without depending on installed plugins. Direct invocations take
both the ordinary fixture and the `no-version` fixture paths.
`test_release_queue` verifies allocation-failure fallback and destruction after
thread-local queue teardown, in addition to allocation-free normal releases.

The aggregate also discovers previously standalone suites such as
`test_ordered_map`, `test_character`, `test_source_data`, `test_offset`,
`test_crc`, `test_utf8`, `test_robin`, `test_json`, `test_base64`,
`test_hash_seed`, and `test_hash_mutation`. `test_string_utils` remains an alias
for `test_util_string`. All native `test_*.c` and `test_*.cpp` sources are included;
`make -C test list` is the authoritative current inventory.

## Notes

- Use `-j16` on the 16-core development machine.
- Run `make clean` when changing compiler driver toolchains across old trees;
  current objects are normally invalidated by `.build-config`.
- Static and shared builds share one object directory, so run configurations
  sequentially rather than concurrently in the same checkout.
- `.build-config` and generated dependency files are build artifacts.
