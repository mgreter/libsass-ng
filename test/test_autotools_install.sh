#!/bin/sh
# Exercise the installed static archive using only installed pkg-config metadata.
set -eu
if test "$#" -lt 2 || test "$#" -gt 3; then
  echo "usage: $0 PREFIX BUILD_DIRECTORY [SASSC_SOURCE_DIRECTORY]" >&2
  exit 2
fi
prefix=$(cd "$1" && pwd)
mkdir -p "$2"
build=$(cd "$2" && pwd)
: "${CC:=cc}"
: "${CXX:=c++}"
: "${PKG_CONFIG:=pkg-config}"
pc="$prefix/lib/pkgconfig/libsass.pc"
archive="$prefix/lib/libsass.a"
test -f "$pc"
test -f "$archive"
cflags=$($PKG_CONFIG --cflags "$pc")
libs=$($PKG_CONFIG --static --libs "$pc")
# Force the archive even when the same prefix also contains a shared library.
# Retain the metadata's dependency order after it.
static_libs=
found=no
for flag in $libs; do
  if test "$flag" = -lsass; then
    static_libs="$static_libs $archive"
    found=yes
  else
    static_libs="$static_libs $flag"
  fi
done
test "$found" = yes
cat > "$build/installed-consumer.c" <<'EOF'
#include <sass.h>
#include <stdio.h>
#include <string.h>
int main(void) {
  const char source[] = ".a {color: red}";
  struct SassCompiler* compiler = sass_make_compiler();
  struct SassImport* input = NULL;
  int status;
  const char* output;
  if (!compiler) return 1;
  if (sass_make_content_import_copy(source, sizeof(source) - 1, "installed-test.scss", &input) != SASS_CONTENT_OK) {
    sass_delete_compiler(compiler);
    return 1;
  }
  sass_compiler_set_output_style(compiler, SASS_STYLE_COMPRESSED);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  if (!sass_compiler_get_status(compiler)) sass_compiler_compile(compiler);
  if (!sass_compiler_get_status(compiler)) sass_compiler_render(compiler);
  status = sass_compiler_get_status(compiler);
  output = sass_compiler_get_output_string(compiler);
  if (!status && (!output || strcmp(output, ".a{color:red}\n"))) {
    if (output) fputs(output, stderr);
    status = 1;
  }
  if (sass_compiler_get_status(compiler)) fputs(sass_error_get_formatted(sass_compiler_get_error(compiler)), stderr);
  sass_delete_compiler(compiler);
  return status;
}
EOF
# Compiler variables and pkg-config output intentionally undergo shell splitting,
# matching the conventional CC/CFLAGS and pkg-config interface.
$CC ${CPPFLAGS:-} ${CFLAGS:-} $cflags -c "$build/installed-consumer.c" -o "$build/installed-consumer.o"
$CXX ${LDFLAGS:-} "$build/installed-consumer.o" $static_libs ${LIBS:-} -o "$build/installed-consumer"
"$build/installed-consumer"
if test "$#" = 3; then
  $CC ${CPPFLAGS:-} ${CFLAGS:-} $cflags -DSASSC_VERSION='"installed-consumer-test"' \
    -c "$3/sassc.c" -o "$build/installed-sassc.o"
  sassc_libs=
  case $($CXX -dumpmachine) in
    *mingw*|*windows-gnu*) sassc_libs=-lshell32 ;;
  esac
  $CXX ${LDFLAGS:-} "$build/installed-sassc.o" $static_libs $sassc_libs ${LIBS:-} -o "$build/installed-sassc"
  output=$(printf '.a {color: red}\n' | "$build/installed-sassc" --style=compressed --)
  test "$output" = '.a{color:red}'
fi
echo 'Installed static LibSass consumer passed'
