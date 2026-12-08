# LibSass NG

[![GitHub CI](https://github.com/mgreter/libsass-ng/actions/workflows/build-and-test.yml/badge.svg?branch=libsass-ng-dez-26)](https://github.com/mgreter/libsass-ng/actions/workflows/build-and-test.yml)
[![Coverage and CodeQL](https://github.com/mgreter/libsass-ng/actions/workflows/analysis.yml/badge.svg?branch=libsass-ng-dez-26)](https://github.com/mgreter/libsass-ng/actions/workflows/analysis.yml)

LibSass NG is an independent fork of [LibSass](https://github.com/sass/libsass),
a Sass compiler written in C++ with a [C API](docs/api-doc.md). It aims to add
compatibility with current [Dart Sass](https://sass-lang.com/dart-sass), the
canonical Sass implementation, and newer Sass and CSS features. Compatibility
is a work in progress, not a claim of complete equivalence.

The original Sass project [deprecated LibSass](https://sass-lang.com/blog/libsass-is-deprecated);
that announcement applies to the upstream project, not the development plans of
this fork. This fork is independently developed by Marcel Greter ([@mgreter]),
its sole current developer. Marcel formerly served as a main maintainer of
LibSass and SassC, but is no longer affiliated with the original Sass project.

LibSass is a library rather than a command-line application. Use the separate
[SassC NG](https://github.com/mgreter/sassc-ng) frontend to compile stylesheets
from the command line, or integrate the public API into an application or language
binding. Existing upstream bindings may require changes and are not automatically
compatible with this fork.

## Start here

- [Build and install](docs/build.md), including MSVC package staging
- [C API overview](docs/api-doc.md) and [compiler examples](docs/api-compiler-example.md)
- [Developing and testing](docs/developing.md)
- [All documentation](docs/README.md)
- [Visual Studio solution overview](win/README.md)

## Testing

From the LibSass checkout, initialize the spec submodule and run both suites:

```sh
git submodule update --init sass-spec
make -j32 test
```

`make -j32 test-native` runs the C/C++ suites; `make -j32 test-specs` runs
Sass spec through the public C API. The native spec runner does not need npm or
Ruby. `./script/spec` invokes the runner; scripts in `script` are mainly for CI.

- [Developing and testing](docs/developing.md): prerequisites, focused tests and CI
- [Native Sass spec runner](docs/spec-runner.md): options, diagnostics and limits
- [HRX utility](docs/hrx-util.md): archive commands and extraction safety
- [Selected test investigations](docs/test-history.md): dated historical results

## Building and compatibility

See the [build guide](docs/build.md) for supported toolchains, dependencies,
installation, and Windows package staging. Sass language behavior is checked
against the Sass spec and Dart Sass, but passing a particular test suite or
configuration does not guarantee complete compatibility. See the
[development guide](docs/developing.md) for test scope and limitations.

## History and credits

LibSass was originally created by [Aaron Leung](https://github.com/akhleung)
and [Hampton Catlin](https://github.com/hcatlin), with initial development
supported by [Moovweb](https://www.moovweb.com). Marcel Greter and
[Michael Mifsud](https://github.com/xzyfer) were among its past maintainers.
Sass was originally conceived by Hampton Catlin; [Natalie Weizenbaum](https://github.com/nex3),
[Chris Eppstein](https://github.com/chriseppstein), and many other contributors
have shaped the language. See [sass-lang.com](https://sass-lang.com) for more
about Sass.

## License

[MIT](LICENSE).

[@mgreter]: https://github.com/mgreter
