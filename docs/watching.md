# Building a file watcher

LibSass compiles on request; the host supplies file watching and scheduling. A
simple watcher can compile an entry point, copy the included-file paths, and
replace its watch set after each compilation. Create a fresh compiler for each
run and reapply its settings, entry point and callbacks.

After a successful compile, obtain the inventory before deleting the compiler:

```c
size_t count = sass_compiler_get_included_files_count(compiler);
for (size_t i = 0; i < count; ++i) {
  const char *path = sass_compiler_get_included_file_path(compiler, i);
  if (path) {
    /* Copy path into the host's watch set. */
  }
}
```

This fragment assumes `<sass.h>` and a live compiler. Paths are borrowed from
the compiler; copy them before deleting it. Keep watching the entry point even
when compilation fails. A failed import may not appear in the included-file
list, so also monitor relevant directories or use another mechanism to retry
when missing files appear. For virtual sources or custom importers, track the
host's own source dependencies as well as filesystem paths. Watch events can
be coalesced, and a change during compilation should schedule another run.
