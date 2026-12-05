# Sass values in the C API

`SassValue` is LibSass's opaque C handle for a Sass value. It is used by custom-function callbacks to receive arguments and return results, and by hosts that need to construct, inspect, combine, or stringify Sass values. Include `<sass/values.h>`.

## Types and safe access

Use `sass_value_get_tag` or an `sass_value_is_*` predicate before calling a type-specific getter or setter. Accessing a value with the wrong type is undefined behavior. API handles must be non-NULL unless a function explicitly permits NULL; `sass_delete_value` is the exception and accepts NULL.

The public `SassValueType` enum includes booleans, numbers, colors, strings, lists, maps, null, errors, warnings, functions, calculations, calculation operations, mixins, and modules. This C API provides creators and accessors only for some of those tags; a tag's presence does not imply a corresponding C constructor or predicate exists.

Common constructors are `sass_make_null`, `sass_make_boolean`, `sass_make_number(value, unit)`, `sass_make_color(r, g, b, a)`, `sass_make_list(separator, is_bracketed)`, and `sass_make_map`. Use `sass_value_op` for Sass operators and `sass_value_stringify(value, compressed, precision)` to obtain a new string value.

## Ownership

Values are reference-counted. The caller owns values returned by constructors, `sass_clone_value`, `sass_value_op`, `sass_value_stringify`, `sass_list_pop`, and `sass_list_shift`; release them with `sass_delete_value` when finished. A custom-function callback transfers ownership of its returned value to LibSass.

Values obtained from `sass_list_at`, `sass_list_get_value`, `sass_map_get`, or map-iterator getters are borrowed references. Do not delete them; they remain valid while the container retains them. Clone one with `sass_clone_value` if it must outlive the container or be returned independently from a callback.

`sass_list_push`, `sass_list_set_value`, and `sass_map_set` retain their own reference to each supplied value. The caller still owns its reference and should normally delete it after insertion. A container releases the references it holds when deleted. Do not mutate a value or its nested values after using it as a map key: cached hashes can persist even after removal. Build a new key instead.

## Strings, errors, and warnings

Use the length-aware `sass_make_string_*`, `sass_make_error_*`, and `sass_make_warning_*` functions and check their `SassContentStatus`. The `_copy` functions copy bytes; `_borrow` also copies before returning, so the caller retains its buffer; `_take` releases the supplied `SassBuffer` only on success. A NULL pointer with zero length represents empty content; a NULL pointer with nonzero length and embedded NUL bytes are rejected. Creator output is set to NULL on failure when the output pointer is valid. The corresponding setters follow the same copy/borrow/take rules and reject values of the wrong type.

For `_take`, `SassBuffer.release` is called when ownership transfers; a NULL release callback selects `sass_free_memory`. A custom release callback and its cookie must remain valid until called and must not throw. Use the same ownership/status rules for `sass_string_set_value_*`, `sass_error_set_message_*`, and `sass_warning_set_message_*`.

Returning a Sass error value from a custom function fails that function call and compilation. Returning a warning value emits a warning and evaluates to Sass null. Use `sass_make_error_*` or `sass_make_warning_*` to construct them.

## Lists and maps

A list records its separator (`SASS_COMMA`, `SASS_SPACE`, `SASS_DIV`, or `SASS_UNDEF`) and whether it is bracketed. `SASS_UNDEF` is useful when a singleton or empty list has no determined separator. List accessors return NULL for an out-of-range index; `sass_list_pop` and `sass_list_shift` return a new owned reference, or NULL for an empty list.

Maps are populated with `sass_map_set` and queried with `sass_map_get`; a missing key returns NULL. Iterate with `sass_map_make_iterator`, check `sass_map_iterator_exhausted`, read the borrowed key/value, advance with `sass_map_iterator_next`, and release the iterator with `sass_map_delete_iterator`. The iterator retains the map, so the map handle may be released while iteration continues. Mutating a map during iteration is memory-safe, but entries may be skipped or visited more than once.

## Numbers and colors

Numbers pair a `double` with a unit string. Use `sass_number_get_value`, `sass_number_get_unit`, and the corresponding setters; `sass_number_reduce` and `sass_number_normalize` provide unit operations.

`sass_make_color` creates a legacy RGB color. RGB channels use 0–255 and alpha uses 0–1; values are not clamped. RGB channel access on colors in other spaces converts to/from legacy RGB. Setting RGB channels may change other channels or their missing status; setting alpha changes only alpha. Missing RGB or alpha reads as zero. A missing channel in another color space can affect conversion of all RGB components. Conversion failures are reported to stderr, and RGB getters return NaN.

## Example

See [the value API example](api-value-example.md) for construction, stringification, and cleanup.
