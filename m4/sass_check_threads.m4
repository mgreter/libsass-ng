# SASS_CHECK_THREADS
# ------------------
# Test the stack-query APIs too: libc may provide some pthread stubs without
# providing pthread_attr_getstack, which environment.cpp needs on FreeBSD.
AC_DEFUN([SASS_CHECK_THREADS], [
  AC_REQUIRE([AC_PROG_CXX])
  AC_ARG_VAR([PTHREAD_CFLAGS], [compiler flags for POSIX threads])
  AC_ARG_VAR([PTHREAD_LIBS], [linker flags for POSIX threads])
  AC_LANG_PUSH([C++])
  sass_save_CXXFLAGS=$CXXFLAGS
  sass_save_LIBS=$LIBS
  sass_threads_found=no
  AC_MSG_CHECKING([for thread compiler and linker flags])
  for sass_threads in user pthread pthreads mt lpthread lpthreads none; do
    AS_CASE([$sass_threads],
      [user], [sass_thread_cflags=$PTHREAD_CFLAGS; sass_thread_libs=$PTHREAD_LIBS
        test -n "$PTHREAD_CFLAGS$PTHREAD_LIBS" || continue],
      [pthread], [sass_thread_cflags=-pthread; sass_thread_libs=-pthread],
      [pthreads], [sass_thread_cflags=-pthreads; sass_thread_libs=-pthreads],
      [mt], [sass_thread_cflags=-mt; sass_thread_libs=-mt],
      [lpthread], [sass_thread_cflags=; sass_thread_libs=-lpthread],
      [lpthreads], [sass_thread_cflags=; sass_thread_libs=-lpthreads],
      [none], [sass_thread_cflags=; sass_thread_libs=])
    CXXFLAGS="$sass_save_CXXFLAGS -std=c++11 $sass_thread_cflags"
    LIBS="$sass_thread_libs $sass_save_LIBS"
    AC_LINK_IFELSE([AC_LANG_PROGRAM([[
#include <thread>
#ifndef _WIN32
# include <pthread.h>
# ifdef __FreeBSD__
#  include <pthread_np.h>
# endif
static void* sass_thread_entry(void*) { return 0; }
#endif
]], [[
  std::thread worker([] {});
  worker.join();
#ifndef _WIN32
  pthread_t thread;
  if (pthread_create(&thread, 0, sass_thread_entry, 0) != 0) return 1;
  pthread_join(thread, 0);
# if defined(__APPLE__)
  if (!pthread_get_stackaddr_np(pthread_self())) return 1;
  if (!pthread_get_stacksize_np(pthread_self())) return 1;
# elif defined(__linux__) || defined(__FreeBSD__)
  pthread_attr_t attr;
  void* address = 0;
  size_t size = 0;
#  if defined(__FreeBSD__)
  pthread_attr_init(&attr);
  pthread_attr_get_np(pthread_self(), &attr);
#  else
  pthread_getattr_np(pthread_self(), &attr);
#  endif
  pthread_attr_getstack(&attr, &address, &size);
  pthread_attr_destroy(&attr);
# endif
#endif
]])], [sass_threads_found=yes; break])
  done
  CXXFLAGS=$sass_save_CXXFLAGS
  LIBS=$sass_save_LIBS
  AS_IF([test "x$sass_threads_found" != xyes], [
    AC_MSG_RESULT([not found])
    AC_MSG_ERROR([unable to link the thread and stack-query APIs; set PTHREAD_CFLAGS and PTHREAD_LIBS])
  ])
  PTHREAD_CFLAGS=$sass_thread_cflags
  PTHREAD_LIBS=$sass_thread_libs
  AC_MSG_RESULT([$PTHREAD_CFLAGS $PTHREAD_LIBS])
  AC_SUBST([PTHREAD_CFLAGS])
  AC_SUBST([PTHREAD_LIBS])
  AC_LANG_POP([C++])
])
