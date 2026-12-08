# LibSass documentation

LibSass is a C++ Sass compiler with a C API. Use it from an application or a
language binding to compile stylesheets, provide custom functions and importers,
and inspect results and diagnostics. [SassC](https://github.com/mgreter/sassc-ng)
is a command-line client.

## Start here

- [Build LibSass](build.md)
- [C API overview and ownership](api-doc.md)
- [Compile a stylesheet](api-compiler.md) and [complete C examples](api-compiler-example.md)
- [Developing and testing](developing.md)
- [Native Sass spec runner](spec-runner.md)
- [HRX utility](hrx-util.md)
- [Selected test investigations](test-history.md)

## Implementor reference

- [Imports and entry points](api-import.md)
- [Custom functions](api-function.md) and [function examples](api-function-example.md)
- [Custom importers](api-importer.md) and [importer examples](api-importer-example.md)
- [Sass values](api-value.md) and [value examples](api-value-example.md)
- [Diagnostics and traces](api-error.md)
- [Runtime variables](api-variable.md)
- [Content ownership](api-content.md)
- [Virtual filesystem](api-vfs.md)
- [HRX archives](api-hrx.md)
- [Plugins](dev-plugins.md)
- [Building a file watcher](watching.md)

Public declarations and exact signatures are in [include/sass](../include/sass);
include `<sass.h>` to access the complete C API. Check the version and behavior
of the library against the headers used by your application. For language
compatibility information, see the [Sass documentation](https://sass-lang.com/).
