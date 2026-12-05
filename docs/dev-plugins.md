# Native plugins

LibSass can discover native plugins from directories before compilation. Call
`sass_compiler_load_plugins(compiler, paths)` with paths separated by `:` on
Unix or `;` on Windows. The loader looks for shared libraries in those
directories. Use only plugins and directories you trust: plugin code runs inside
your process with its privileges. The virtual-only compiler read policy denies
plugin discovery; see [VFS read policies](api-vfs.md).

A plugin exports `libsass_get_version`, returning the LibSass version against
which it was built, and can export `libsass_init_plugin`, which receives the
compiler and can register [functions](api-function.md) or
[importers](api-importer.md). Use C linkage and the platform's exported-symbol
attribute when building a C++ plugin. The loader checks version compatibility;
it rejects unknown or incompatible versions. Link the host and plugin against
compatible LibSass builds and runtime libraries. Plugin discovery may report
loading errors on stderr; `sass_compiler_load_plugins` does not return a status.

For example, load a directory before setting up the entry point:

```c
struct SassCompiler *compiler = sass_make_compiler();
if (!compiler) {
  /* Report allocation failure. */
} else {
  sass_compiler_load_plugins(compiler, "plugins");
  /* Configure and compile; delete the compiler when finished. */
}
```

Callbacks and their cookies must remain valid while the compiler uses them.
See the [compiler example](api-compiler-example.md) for a complete lifecycle.
