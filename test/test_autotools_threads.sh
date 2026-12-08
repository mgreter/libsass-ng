#!/bin/sh
# Link-probe regressions, including a simulated libc with incomplete pthreads.
set -eu
if test "$#" != 1; then
  echo "usage: $0 BUILD_DIRECTORY" >&2
  exit 2
fi
source=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
mkdir -p "$1"
build=$(cd "$1" && pwd)
export TMPDIR="$build"
: "${CXX:=c++}"
SASS_REAL_CXX=$CXX
export SASS_REAL_CXX
cp "$source/m4/sass_check_threads.m4" "$build/sass_check_threads.m4"
cat > "$build/configure.ac" <<'EOF'
AC_INIT([thread-probe-test], [1])
AC_USE_SYSTEM_EXTENSIONS
AC_PROG_CXX
m4_include([sass_check_threads.m4])
SASS_CHECK_THREADS
AC_CONFIG_FILES([flags])
AC_OUTPUT
EOF
cat > "$build/flags.in" <<'EOF'
PTHREAD_CFLAGS=@PTHREAD_CFLAGS@
PTHREAD_LIBS=@PTHREAD_LIBS@
EOF
cat > "$build/thread-cxx" <<'EOF'
#!/bin/sh
probe=no
for arg do
  case "$arg" in
    *.cpp) if test -f "$arg" && grep -q sass_thread_entry "$arg"; then
      probe=yes
      # Do not let a pthread_create-only probe pass this regression.
      grep -q pthread_attr_getstack "$arg" || exit 1
      grep -q pthread_attr_get_np "$arg" || exit 1
    fi ;;
  esac
done
if test "$probe" = yes; then
  case "$SASS_THREAD_TEST_MODE" in
    missing) exit 1 ;;
    preferred) case " $* " in *' -pthread '*) ;; *) exit 1 ;; esac ;;
    fallback) case " $* " in *' -pthread '*|*' -pthreads '*|*' -mt '*) exit 1 ;; esac ;;
    override) case " $* " in *' -DSASS_THREAD_OVERRIDE '*) ;; *) exit 1 ;; esac ;;
  esac
fi
exec $SASS_REAL_CXX "$@"
EOF
chmod +x "$build/thread-cxx"
(cd "$build" && autoconf)
for mode in preferred fallback override missing; do
  mkdir -p "$build/$mode"
  if test "$mode" = override; then
    cflags=-DSASS_THREAD_OVERRIDE
    libs=-pthread
  else
    cflags=
    libs=
  fi
  if (cd "$build/$mode" && SASS_THREAD_TEST_MODE=$mode CXX="$build/thread-cxx" \
      PTHREAD_CFLAGS=$cflags PTHREAD_LIBS=$libs ../configure > configure.out 2>&1); then
    if test "$mode" = missing; then
      echo 'Thread detection incorrectly accepted unavailable APIs' >&2
      exit 1
    fi
  else
    if test "$mode" != missing; then
      cat "$build/$mode/configure.out" >&2
      exit 1
    fi
    grep -q 'unable to link the thread and stack-query APIs' "$build/$mode/configure.out"
  fi
done
grep -qx 'PTHREAD_CFLAGS=-pthread' "$build/preferred/flags"
grep -qx 'PTHREAD_LIBS=-pthread' "$build/preferred/flags"
grep -qx 'PTHREAD_CFLAGS=' "$build/fallback/flags"
grep -qx 'PTHREAD_LIBS=-lpthread' "$build/fallback/flags"
grep -qx 'PTHREAD_CFLAGS=-DSASS_THREAD_OVERRIDE' "$build/override/flags"
grep -qx 'PTHREAD_LIBS=-pthread' "$build/override/flags"
echo 'Autotools thread detection: preferred, fallback, override and failure passed'
