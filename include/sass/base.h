/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#ifndef SASS_BASE_H
#define SASS_BASE_H

/////////////////////////////////////////////////////////////////////////
// General C-API contract (applies to all LibSass headers):
// - Handles (e.g. `struct SassCompiler*`, `struct SassValue*`, `struct
//   SassImport*`) passed to any API function must not be NULL, unless the
//   function explicitly documents otherwise. Passing NULL is a programming
//   error with undefined behavior. Usually the process aborts, either with
//   a "Null-Pointer passed to ...::unwrap" message or a plain crash.
// - String arguments may be NULL where documented. Out-of-range indexes
//   return NULL (or are ignored by setters) instead of failing.
// - Enum arguments outside the declared values are ignored by setters
//   (the previous value is kept); `sass_make_list` falls back to
//   `SASS_UNDEF`. `SASS_STYLE_TO_CSS` is internal and not accepted as
//   an output style.
// - Errors during compilation are never reported via aborts; query them
//   with `sass_compiler_get_status` and `sass_compiler_get_error`.
/////////////////////////////////////////////////////////////////////////

#ifdef _MSC_VER
  #pragma warning(disable : 4503)
  #ifndef _SCL_SECURE_NO_WARNINGS
    #define _SCL_SECURE_NO_WARNINGS
  #endif
  #ifndef _CRT_SECURE_NO_WARNINGS
    #define _CRT_SECURE_NO_WARNINGS
  #endif
  #ifndef _CRT_NONSTDC_NO_DEPRECATE
    #define _CRT_NONSTDC_NO_DEPRECATE
  #endif
#endif

// Work around lack of `noexcept` keyword support in VS2013
#if defined(_MSC_VER) && (_MSC_VER <= 1800) && !defined(_ALLOW_KEYWORD_MACROS)
#define _ALLOW_KEYWORD_MACROS 1
#define noexcept throw( )
#endif

// Load some POD types
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

// Include forward declarations
#include <sass/fwdecl.h>

// Include enumerations
#include <sass/enums.h>

#ifdef __GNUC__
  #define DEPRECATED(func) func __attribute__ ((deprecated))
#elif defined(_MSC_VER)
  #define DEPRECATED(func) __declspec(deprecated) func
#else
  #pragma message("WARNING: You need to implement DEPRECATED for this compiler")
  #define DEPRECATED(func) func
#endif

#ifdef _WIN32

/* You should define ADD_EXPORTS *only* when building the DLL. */
  #ifdef ADD_EXPORTS
    #define ADDAPI __declspec(dllexport)
  #else
    #define ADDAPI
  #endif
  /* Match the library ABI even when consumers change their default calling convention. */
  #define ADDCALL __cdecl

#else /* _WIN32 not defined. */

  /* Define with no value on non-Windows OSes. */
  #define ADDAPI
  #define ADDCALL

#endif

#ifdef __cplusplus
extern "C" {
#endif

  // Owned bytes for content-taking APIs. NULL release selects sass_free_memory.
  // A non-NULL release and its cookie must remain valid until invoked; callbacks
  // must not throw exceptions. Each API specifies when ownership transfers.
  typedef void (ADDCALL *SassBufferRelease)(void* cookie, char* bytes, size_t length);
  struct SassBuffer {
    char* bytes;
    size_t length;
    SassBufferRelease release;
    void* release_cookie;
  };

  // Status for length-aware content APIs. Embedded NUL is rejected where the
  // underlying API exposes NUL-terminated strings without a byte length.
  enum SassContentStatus {
    SASS_CONTENT_OK = 0, SASS_CONTENT_INVALID_ARGUMENT,
    SASS_CONTENT_EMBEDDED_NUL, SASS_CONTENT_OUT_OF_MEMORY,
    SASS_CONTENT_INTERNAL_ERROR
  };

  // Change the virtual current working directory
  // ADDAPI void ADDCALL sass_chdir(const char* path);

  // Prints message to stderr with color for windows
  ADDAPI void ADDCALL sass_print_stdout(const char* message);
  ADDAPI void ADDCALL sass_print_stderr(const char* message);

  // Return implemented sass language version
  ADDAPI const char* ADDCALL libsass_version(void);

  // Return the compiled libsass language (hard-coded)
  // This is hard-coded with the library on compilation!
  ADDAPI const char* ADDCALL libsass_language_version(void);

  // Allocate a memory block on the heap of (at least) [size].
  // Make sure to release to acquired memory at some later point via
  // `sass_free_memory`. You need to go through my utility function in
  // case your code and my main program don't use the same memory manager.
  // Returns NULL if the memory could not be allocated (like `malloc`).
  ADDAPI void* ADDCALL sass_alloc_memory(size_t size);

  // Allocate a memory block on the heap and copy [string] into it.
  // Make sure to release to acquired memory at some later point via
  // `sass_free_memory`. You need to go through my utility function in
  // case your code and my main program don't use the same memory manager.
  // Returns NULL if [str] is NULL or the memory could not be allocated.
  ADDAPI char* ADDCALL sass_copy_c_string(const char* str);

  // Deallocate libsass heap memory
  ADDAPI void ADDCALL sass_free_memory(void* ptr);
  ADDAPI void ADDCALL sass_free_c_string(char* ptr);

#ifdef __cplusplus
} // __cplusplus defined.
#endif

#endif
