# HRX utility

`hrx-util` is an optional command-line tool for inspecting and creating HRX
archives. For the library API, see [HRX archives](api-hrx.md).

## Build and install

From the LibSass root:

```sh
make -j32 hrx
make -j32 install-hrx-util
```

The executable is `bin/hrx-util` (`.exe` on Windows). The separate install target
uses `$(DESTDIR)$(PREFIX)/bin` (or `$(DESTDIR)$(bindir)` with Autotools). Normal
library installation does not install it. CMake can build the utility with
`-DLIBSASS_BUILD_TOOLS=ON`, but does not install it.

## Commands

```sh
hrx-util list archive.hrx
hrx-util cat archive.hrx path/to/file.scss
hrx-util pack path/to/file.scss source.scss > archive.hrx
hrx-util unpack archive.hrx new-directory
```

`pack` accepts pairs of archive paths and source files and writes the archive to
standard output. It accepts UTF-8 text, does not infer directory entries, and
rejects invalid or duplicate HRX paths. When reading, duplicate paths warn on
stderr and the last entry wins; file/ancestor conflicts remain invalid.

`unpack` requires a destination that does not already exist and never overwrites
existing files. A failure can leave a partial directory for inspection.

## Extraction safety

Extraction uses path-based checks; it does not defend against concurrent
directory replacement. Protect all destination ancestors and the newly created
extraction tree from untrusted writers throughout extraction. Check the process
umask and inherited ACLs: a trusted parent alone does not ensure that newly
created directories are protected.
