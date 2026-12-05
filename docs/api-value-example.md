# Sass value example

This standalone example creates a number with a unit, stringifies it, and releases both owned values. `sass_value_stringify` returns a new value tagged as a string.

```c
#include <stdio.h>
#include <sass/values.h>

int main(void)
{
  struct SassValue* number = sass_make_number(42, "px");
  if (!number) return 1;

  struct SassValue* text = sass_value_stringify(number, false, 10);
  sass_delete_value(number);
  if (!text || !sass_value_is_string(text)) {
    sass_delete_value(text);
    return 1;
  }

  puts(sass_string_get_value(text));
  sass_delete_value(text);
  return 0;
}
```

It prints `42px`. Build with the LibSass public include directory and link against the LibSass library installed for your platform.
