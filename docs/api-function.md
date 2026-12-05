# Custom functions

LibSass custom functions let a host application implement Sass-callable functions in C or C++. A function is registered on a compiler and is available to Sass compiled by that compiler.

## Registering a function

Include `<sass/compiler.h>` and `<sass/function.h>`. Create a function with `sass_make_function(signature, callback, cookie)`, then pass it to `sass_compiler_add_custom_function`. The compiler takes ownership of the function descriptor; do not delete it after registration. The cookie is an opaque pointer owned by the application, not LibSass, and must remain valid for every callback invocation (normally until the compiler is deleted).

The signature is parsed when the function is registered. It uses Sass function-signature syntax, including named parameters, defaults, and a trailing rest parameter, for example:

```c
"scale-by($value, $factor: 2)"
"collect($first, $rest...)"
```

Malformed signatures are reported through the compiler's error/status API. A non-NULL function handle does not mean its signature parsed successfully. `sass_make_function` returns NULL for a NULL signature or callback, or if it cannot create the descriptor.

## Callback contract

The callback type is:

```c
typedef struct SassValue* (*SassFunctionLambda)(
  struct SassValue* arguments,
  struct SassCompiler* compiler,
  void* cookie);
```

`arguments` is a borrowed, comma-separated Sass list in parameter order, after Sass has applied named arguments and defaults. A rest parameter, when present, is the final list item. The list and its elements are borrowed; check each value's type before using a type-specific accessor. Do not delete the arguments or their elements. Clone borrowed values with `sass_clone_value` if you need an independent value.

Return a newly owned `SassValue`; LibSass takes ownership of the returned reference. To return an argument or one of its nested values, prefer returning a clone. A C NULL pointer is not Sass `null`: it means the callback did not return a value and causes a function evaluation error. Return `sass_make_null()` for Sass null.

A value made with `sass_make_error_*` fails the compilation with its message. A value made with `sass_make_warning_*` emits a warning and evaluates to Sass null. These are returned values, not exceptions; do not allow C++ exceptions to escape through the callback boundary.

## Lifetime and errors

The compiler owns each function descriptor after registration and releases it when the compiler is deleted. Keep callback code and cookie storage valid for that interval. Check `sass_compiler_get_status` after registration or compilation; signature errors and callback-return errors are compiler errors. Once compilation has failed, use a new compiler for a retry.

## Example

See [the custom-function example](api-function-example.md) for a complete in-memory compilation.

## Relevant API

```c
#include <sass/compiler.h>
#include <sass/function.h>

struct SassFunction* sass_make_function(
  const char* signature, SassFunctionLambda lambda, void* cookie);
void sass_compiler_add_custom_function(
  struct SassCompiler* compiler, struct SassFunction* function);
```

The function descriptor also has `sass_delete_function` and getters for its signature, callback, and cookie. Do not call `sass_delete_function` on a descriptor after handing it to a compiler.
