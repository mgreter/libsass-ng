# Runtime variables

Inside a custom function callback, `sass_env_get_lexical(compiler, name)` looks
up a variable visible at the call site; `sass_env_get_global` looks only in the
root scope. Names are passed without `$`. A missing variable returns NULL.
Returned values are borrowed from the environment: do not delete them and do
not retain them beyond the callback or environment lifetime.

`sass_env_set_lexical` and `sass_env_set_global` update existing variables and
return `true` on success or `false` if the name cannot be found. They do not
create variables. The caller retains its value reference and releases it after
setting; the environment retains the value it needs. For example, inside a
registered function callback:

```c
struct SassValue *current = sass_env_get_global(compiler, "spacing");
if (current && sass_value_is_number(current)) {
  struct SassValue *replacement = sass_make_number(12, "px");
  if (!replacement) {
    /* Return an appropriate function error to the caller. */
  } else {
    bool updated = sass_env_set_global(compiler, "spacing", replacement);
    sass_delete_value(replacement);
    if (!updated) {
      /* Report that the variable no longer exists. */
    }
  }
}
```

This fragment assumes `<sass.h>` and a live `compiler` supplied to a custom
function. See [custom functions](api-function.md) for callback registration,
return values and error handling.
