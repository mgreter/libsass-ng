/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#include "capi_values.hpp"
#include "capi_guard.hpp"
#include "capi_content.hpp"

#include "exceptions.hpp"
#include "ast_colors.hpp"

#include <limits>

extern "C" {

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  using namespace Sass;

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  struct SassMapIterator {
    // Keeps the map alive while the iterator exists
    MapObj map;
    // An index (unlike raw iterators) can't dangle when the map is
    // altered; every access is bounds-checked against the current size
    size_t index;
  };

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  static Map* getMap(struct SassValue* value) { return Value::unwrap(value).isaMap(); }
  static List* getList(struct SassValue* value) { return Value::unwrap(value).isaList(); }
  static Null* getNull(struct SassValue* value) { return Value::unwrap(value).isaNull(); }
  static Value* getValue(struct SassValue* value) { return Value::unwrap(value).isaValue(); }
  static Number* getNumber(struct SassValue* value) { return Value::unwrap(value).isaNumber(); }
  static String* getString(struct SassValue* value) { return Value::unwrap(value).isaString(); }
  static Boolean* getBoolean(struct SassValue* value) { return Value::unwrap(value).isaBoolean(); }
  static Color* getColor(struct SassValue* value) { return Value::unwrap(value).isaColor(); }
  static CustomError* getError(struct SassValue* value) { return Value::unwrap(value).isaCustomError(); }
  static CustomWarning* getWarning(struct SassValue* value) { return Value::unwrap(value).isaCustomWarning(); }

  // Return another reference to an existing value. We simply re-use the reference counted
  // object and re-implement the memory handling also partially here (SharedImpl lite).
  static struct SassValue* newSassValue(Value* value) { value->refcount += 1; return value->wrap(); }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // The new length-aware APIs reject NUL rather than silently truncating.
  static SassContentStatus prepareValueContent(const char* data, size_t length, char** out)
  {
    SassContentStatus status = copyContent(data, length, out);
    if (status != SASS_CONTENT_OK || *out) return status;
    return copyContent("", 0, out);
  }
  // Construct a string from copied content.
  SassContentStatus ADDCALL sass_make_string_copy(const char* data, size_t length, bool is_quoted, struct SassValue** out)
  {
    if (!out) return SASS_CONTENT_INVALID_ARGUMENT;
    *out = nullptr;
    char* copy = nullptr;
    SassContentStatus status = prepareValueContent(data, length, &copy);
    if (status != SASS_CONTENT_OK) return status;
    *out = sass_make_string(copy, is_quoted);
    sass_free_memory(copy);
    return *out ? SASS_CONTENT_OK : SASS_CONTENT_OUT_OF_MEMORY;
  }
  // Construct a string from borrowed content, copied before returning.
  SassContentStatus ADDCALL sass_make_string_borrow(const char* data, size_t length, bool is_quoted, struct SassValue** out)
  { return sass_make_string_copy(data, length, is_quoted, out); }
  // Transfer string content only on success.
  SassContentStatus ADDCALL sass_make_string_take(SassBuffer data, bool is_quoted, struct SassValue** out)
  {
    SassContentStatus status = sass_make_string_copy(data.bytes, data.length, is_quoted, out);
    if (status == SASS_CONTENT_OK) releaseContent(data);
    return status;
  }
  // Construct an error from copied content.
  SassContentStatus ADDCALL sass_make_error_copy(const char* data, size_t length, struct SassValue** out)
  {
    if (!out) return SASS_CONTENT_INVALID_ARGUMENT;
    *out = nullptr;
    char* copy = nullptr;
    SassContentStatus status = prepareValueContent(data, length, &copy);
    if (status != SASS_CONTENT_OK) return status;
    *out = sass_make_error(copy);
    sass_free_memory(copy);
    return *out ? SASS_CONTENT_OK : SASS_CONTENT_OUT_OF_MEMORY;
  }
  // Construct an error from borrowed content, copied before returning.
  SassContentStatus ADDCALL sass_make_error_borrow(const char* data, size_t length, struct SassValue** out)
  { return sass_make_error_copy(data, length, out); }
  // Transfer error content only on success.
  SassContentStatus ADDCALL sass_make_error_take(SassBuffer data, struct SassValue** out)
  {
    SassContentStatus status = sass_make_error_copy(data.bytes, data.length, out);
    if (status == SASS_CONTENT_OK) releaseContent(data);
    return status;
  }
  // Construct a warning from copied content.
  SassContentStatus ADDCALL sass_make_warning_copy(const char* data, size_t length, struct SassValue** out)
  {
    if (!out) return SASS_CONTENT_INVALID_ARGUMENT;
    *out = nullptr;
    char* copy = nullptr;
    SassContentStatus status = prepareValueContent(data, length, &copy);
    if (status != SASS_CONTENT_OK) return status;
    *out = sass_make_warning(copy);
    sass_free_memory(copy);
    return *out ? SASS_CONTENT_OK : SASS_CONTENT_OUT_OF_MEMORY;
  }
  // Construct a warning from borrowed content, copied before returning.
  SassContentStatus ADDCALL sass_make_warning_borrow(const char* data, size_t length, struct SassValue** out)
  { return sass_make_warning_copy(data, length, out); }
  // Transfer warning content only on success.
  SassContentStatus ADDCALL sass_make_warning_take(SassBuffer data, struct SassValue** out)
  {
    SassContentStatus status = sass_make_warning_copy(data.bytes, data.length, out);
    if (status == SASS_CONTENT_OK) releaseContent(data);
    return status;
  }
  // Replace string content with an independently owned copy.
  SassContentStatus ADDCALL sass_string_set_value_copy(struct SassValue* value, const char* data, size_t length)
  {
    if (!value || !getString(value)) return SASS_CONTENT_INVALID_ARGUMENT;
    char* copy = nullptr;
    SassContentStatus status = prepareValueContent(data, length, &copy);
    if (status != SASS_CONTENT_OK) return status;
    status = capiGuard<SassContentStatus>(__func__, SASS_CONTENT_INTERNAL_ERROR, [&]() {
      getString(value)->value(copy); return SASS_CONTENT_OK;
    });
    sass_free_memory(copy);
    return status;
  }
  // Copy borrowed string content before returning.
  SassContentStatus ADDCALL sass_string_set_value_borrow(struct SassValue* value, const char* data, size_t length)
  { return sass_string_set_value_copy(value, data, length); }
  // Transfer string content only after successful replacement.
  SassContentStatus ADDCALL sass_string_set_value_take(struct SassValue* value, SassBuffer data)
  {
    SassContentStatus status = sass_string_set_value_copy(value, data.bytes, data.length);
    if (status == SASS_CONTENT_OK) releaseContent(data);
    return status;
  }
  // Replace error content with an independently owned copy.
  SassContentStatus ADDCALL sass_error_set_message_copy(struct SassValue* value, const char* data, size_t length)
  {
    if (!value || !getError(value)) return SASS_CONTENT_INVALID_ARGUMENT;
    char* copy = nullptr;
    SassContentStatus status = prepareValueContent(data, length, &copy);
    if (status != SASS_CONTENT_OK) return status;
    status = capiGuard<SassContentStatus>(__func__, SASS_CONTENT_INTERNAL_ERROR, [&]() {
      getError(value)->message(copy); return SASS_CONTENT_OK;
    });
    sass_free_memory(copy);
    return status;
  }
  // Copy borrowed error content before returning.
  SassContentStatus ADDCALL sass_error_set_message_borrow(struct SassValue* value, const char* data, size_t length)
  { return sass_error_set_message_copy(value, data, length); }
  // Transfer error content only after successful replacement.
  SassContentStatus ADDCALL sass_error_set_message_take(struct SassValue* value, SassBuffer data)
  {
    SassContentStatus status = sass_error_set_message_copy(value, data.bytes, data.length);
    if (status == SASS_CONTENT_OK) releaseContent(data);
    return status;
  }
  // Replace warning content with an independently owned copy.
  SassContentStatus ADDCALL sass_warning_set_message_copy(struct SassValue* value, const char* data, size_t length)
  {
    if (!value || !getWarning(value)) return SASS_CONTENT_INVALID_ARGUMENT;
    char* copy = nullptr;
    SassContentStatus status = prepareValueContent(data, length, &copy);
    if (status != SASS_CONTENT_OK) return status;
    status = capiGuard<SassContentStatus>(__func__, SASS_CONTENT_INTERNAL_ERROR, [&]() {
      getWarning(value)->message(copy); return SASS_CONTENT_OK;
    });
    sass_free_memory(copy);
    return status;
  }
  // Copy borrowed warning content before returning.
  SassContentStatus ADDCALL sass_warning_set_message_borrow(struct SassValue* value, const char* data, size_t length)
  { return sass_warning_set_message_copy(value, data, length); }
  // Transfer warning content only after successful replacement.
  SassContentStatus ADDCALL sass_warning_set_message_take(struct SassValue* value, SassBuffer data)
  {
    SassContentStatus status = sass_warning_set_message_copy(value, data.bytes, data.length);
    if (status == SASS_CONTENT_OK) releaseContent(data);
    return status;
  }

  // Return the sass tag for a generic sass value (useful for your own case switch)
  SassValueType ADDCALL sass_value_get_tag(struct SassValue* v) { return getValue(v)->getTag(); }

  // Check value for a specific type (dispatch to virtual check methods)
  bool ADDCALL sass_value_is_null(struct SassValue* value) { return getNull(value) != nullptr; }
  bool ADDCALL sass_value_is_number(struct SassValue* value) { return getNumber(value) != nullptr; }
  bool ADDCALL sass_value_is_string(struct SassValue* value) { return getString(value) != nullptr; }
  bool ADDCALL sass_value_is_boolean(struct SassValue* value) { return getBoolean(value) != nullptr; }
  bool ADDCALL sass_value_is_color(struct SassValue* value) { return getColor(value) != nullptr; }
  bool ADDCALL sass_value_is_list(struct SassValue* value) { return getList(value) != nullptr; }
  bool ADDCALL sass_value_is_map(struct SassValue* value) { return getMap(value) != nullptr; }
  bool ADDCALL sass_value_is_error(struct SassValue* value) { return getError(value) != nullptr; }
  bool ADDCALL sass_value_is_warning(struct SassValue* value) { return getWarning(value) != nullptr; }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Getters and setters for Sass_Number (UB if `sass_value_is_number` is false)
  double ADDCALL sass_number_get_value(struct SassValue* number) { return getNumber(number)->value(); }
  void ADDCALL sass_number_set_value(struct SassValue* number, double value) { getNumber(number)->value(value); }
  const char* ADDCALL sass_number_get_unit(struct SassValue* number) { return getNumber(number)->unit().c_str(); }
  void ADDCALL sass_number_set_unit(struct SassValue* number, const char* unit) { capiGuardVoid(__func__, [&]() { getNumber(number)->unit(unit); }); }
  // Normalize number and its units to standard units, e.g. `ms` will become `s` (useful for comparisons)
  void ADDCALL sass_number_normalize(struct SassValue* number) { capiGuardVoid(__func__, [&]() { getNumber(number)->normalize(); }); }
  // Reduce number and its units to a minimal form, e.g. `ms*ms/s` will become `ms` (useful for output)
  void ADDCALL sass_number_reduce(struct SassValue* number) { capiGuardVoid(__func__, [&]() { getNumber(number)->reduce(); }); }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Getters and setters for Sass_String (UB if `sass_value_is_boolean` is false)
  const char* ADDCALL sass_string_get_value(struct SassValue* string) { return getString(string)->value().c_str(); }
  void ADDCALL sass_string_set_value(struct SassValue* string, const char* value) { capiGuardVoid(__func__, [&]() { getString(string)->value(value); }); }
  bool ADDCALL sass_string_is_quoted(struct SassValue* string) { return getString(string)->hasQuotes(); }
  void ADDCALL sass_string_set_quoted(struct SassValue* string, bool quoted) { getString(string)->hasQuotes(quoted); }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Getters and setters for Sass_Boolean (UB if `sass_value_is_number` is false)
  bool ADDCALL sass_boolean_get_value(struct SassValue* boolean) { return getBoolean(boolean)->value(); }
  void ADDCALL sass_boolean_set_value(struct SassValue* boolean, bool value) { getBoolean(boolean)->value(value); }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // RGB channels use the legacy 0-255 scale, irrespective of the stored space.
  static double getColorChannel(struct SassValue* value, int channel)
  {
    const Color* color = getColor(value);
    if (color->space() == ColorSpaces::rgb) return color->getChannel(channel);
    ColorObj rgb = color->toSpace(ColorSpaces::rgb, color->pstate(), false);
    return rgb->getChannel(channel);
  }

  static void setColorChannel(struct SassValue* value, int channel, double component)
  {
    Color* color = getColor(value);
    if (color->space() == ColorSpaces::rgb) {
      if (channel == 0) color->c0(component);
      else if (channel == 1) color->c1(component);
      else color->c2(component);
    }
    else {
      // Work on a copy: conversion may fail and must not partially mutate the input.
      const Color* original = color;
      ColorObj rgb = original->toSpace(ColorSpaces::rgb, color->pstate());
      if (channel == 0) rgb->c0(component);
      else if (channel == 1) rgb->c1(component);
      else rgb->c2(component);
      ColorObj converted = rgb->toSpace(color->space(), color->pstate());
      color->c0(converted->c0());
      color->c1(converted->c1());
      color->c2(converted->c2());
    }
    color->invalidateHash();
    color->disp("");
    color->parsed(false);
  }

  // Getters and setters for Sass_Color (UB if `sass_value_is_color` is false)
  double ADDCALL sass_color_get_r(struct SassValue* color) { return capiGuard<double>(__func__, std::numeric_limits<double>::quiet_NaN(), [&]() { return getColorChannel(color, 0); }); }
  void ADDCALL sass_color_set_r(struct SassValue* color, double r) { capiGuardVoid(__func__, [&]() { setColorChannel(color, 0, r); }); }
  double ADDCALL sass_color_get_g(struct SassValue* color) { return capiGuard<double>(__func__, std::numeric_limits<double>::quiet_NaN(), [&]() { return getColorChannel(color, 1); }); }
  void ADDCALL sass_color_set_g(struct SassValue* color, double g) { capiGuardVoid(__func__, [&]() { setColorChannel(color, 1, g); }); }
  double ADDCALL sass_color_get_b(struct SassValue* color) { return capiGuard<double>(__func__, std::numeric_limits<double>::quiet_NaN(), [&]() { return getColorChannel(color, 2); }); }
  void ADDCALL sass_color_set_b(struct SassValue* color, double b) { capiGuardVoid(__func__, [&]() { setColorChannel(color, 2, b); }); }
  double ADDCALL sass_color_get_a(struct SassValue* color) { return getColor(color)->getAlpha(); }
  void ADDCALL sass_color_set_a(struct SassValue* color, double a) {
    capiGuardVoid(__func__, [&]() { Color* value = getColor(color); value->alpha(a); value->invalidateHash(); value->disp(""); value->parsed(false); });
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Return the value stored at the given key (or nullptr if it doesn't exist)
  // Hashing/comparing keys may throw (e.g. too deeply nested values)
  struct SassValue* ADDCALL sass_map_get(struct SassValue* map, struct SassValue* key)
  {
    return capiGuard<struct SassValue*>(__func__, nullptr, [&]() -> struct SassValue* {
      auto value = getMap(map)->at(getValue(key));
      if (value.isNull()) return nullptr;
      return Value::wrap(value);
    });
  }

  // Set or create the value in the map for the given key
  // Hashing/comparing keys may throw (e.g. too deeply nested values)
  void ADDCALL sass_map_set(struct SassValue* map, struct SassValue* key, struct SassValue* value)
  {
    capiGuardVoid(__func__, [&]() {
      getMap(map)->insertOrSet(getValue(key), getValue(value));
    });
  }

  // Create an iterator to loop over all key/value pairs of this map.
  // The iterator holds a reference to the map, so it stays valid even if
  // the caller releases the map first. Returns NULL if [map] is not a map.
  struct SassMapIterator* ADDCALL sass_map_make_iterator(struct SassValue* map)
  {
    Map* sassMap = getMap(map);
    if (sassMap == nullptr) return nullptr;
    return capiGuard<struct SassMapIterator*>(__func__, nullptr,
      [&]() -> struct SassMapIterator* {
        return new SassMapIterator{ sassMap, 0 };
      });
  }

  // Delete the iterator after you are done with it (accepts NULL)
  void ADDCALL sass_map_delete_iterator(struct SassMapIterator* it)
  {
    delete it;
  }

  // Get key for the current map iterator position (NULL once exhausted)
  struct SassValue* ADDCALL sass_map_iterator_get_key(struct SassMapIterator* it)
  {
    if (it->index >= it->map->size()) return nullptr;
    return Value::wrap((it->map->begin() + static_cast<Map::ordered_map_type::difference_type>(it->index))->first);
  }

  // Get value for the current map iterator position (NULL once exhausted)
  struct SassValue* ADDCALL sass_map_iterator_get_value(struct SassMapIterator* it)
  {
    if (it->index >= it->map->size()) return nullptr;
    return Value::wrap((it->map->begin() + static_cast<Map::ordered_map_type::difference_type>(it->index))->second);
  }

  // Returns true once the iterator has reached the end
  bool ADDCALL sass_map_iterator_exhausted(struct SassMapIterator* it)
  {
    return it->index >= it->map->size();
  }

  // Advance the iterator to the next key/value pair (stops at the end)
  void ADDCALL sass_map_iterator_next(struct SassMapIterator* it)
  {
    if (it->index < it->map->size()) it->index += 1;
  }

  /////////////////////////////////////////////////////////////////////////
  // ToDo: should list also have an iterator, is it so useful and cool?
  // ToDo: Index access has the advantage that it is never invalidated.
  /////////////////////////////////////////////////////////////////////////

  // Getters and setters for Sass_List
  size_t ADDCALL sass_list_get_size(struct SassValue* v) { return getList(v)->size(); }

  SassSeparator ADDCALL sass_list_get_separator(struct SassValue* v) { return getList(v)->separator(); }
  void ADDCALL sass_list_set_separator(struct SassValue* v, SassSeparator separator) {
    // Invalid values are ignored
    if (!capiEnumInRange(separator, SASS_COMMA, SASS_UNDEF)) return;
    getList(v)->separator(separator);
  }
  bool ADDCALL sass_list_get_is_bracketed(struct SassValue* v) { return getList(v)->hasBrackets(); }
  void ADDCALL sass_list_set_is_bracketed(struct SassValue* v, bool is_bracketed) { getList(v)->hasBrackets(is_bracketed); }

  void ADDCALL sass_list_push(struct SassValue* list, struct SassValue* value) { capiGuardVoid(__func__, [&]() { getList(list)->append(getValue(value)); }); }
  // void ADDCALL sass_list_unshift(struct SassValue* list, struct SassValue* value) { getList(list)->unshift(getValue(value)); }
  // Returns nullptr if index is out of range
  struct SassValue* ADDCALL sass_list_at(struct SassValue* list, size_t i)
  {
    List* lst = getList(list);
    if (i >= lst->size()) return nullptr;
    return Value::wrap(lst->get(i));
  }
  // Remove and return the last/first item (or nullptr if the list is empty).
  // The item is no longer owned by the list, so the caller receives a new
  // reference and must release it via `sass_delete_value`.
  struct SassValue* ADDCALL sass_list_pop(struct SassValue* list, struct SassValue* value)
  {
    List* lst = getList(list);
    if (lst->empty()) return nullptr;
    ValueObj item = lst->pop();
    return newSassValue(item);
  }
  struct SassValue* ADDCALL sass_list_shift(struct SassValue* list, struct SassValue* value)
  {
    List* lst = getList(list);
    if (lst->empty()) return nullptr;
    ValueObj item = lst->shift();
    return newSassValue(item);
  }

  // Getters and setters for Sass_List values
  // Returns nullptr if index is out of range
  struct SassValue* ADDCALL sass_list_get_value(struct SassValue* v, size_t i)
  {
    List* lst = getList(v);
    if (i >= lst->size()) return nullptr;
    return Value::wrap(lst->get(i));
  }
  // Does nothing if index is out of range
  void ADDCALL sass_list_set_value(struct SassValue* v, size_t i, struct SassValue* value)
  {
    List* lst = getList(v);
    if (i >= lst->size()) return;
    capiGuardVoid(__func__, [&]() { lst->set(i, getValue(value)); });
  }

  // Getters and setters for Sass_Error
  const char* ADDCALL sass_error_get_message(struct SassValue* v) { return getError(v)->message().c_str(); };
  void ADDCALL sass_error_set_message(struct SassValue* v, const char* msg) { capiGuardVoid(__func__, [&]() { getError(v)->message(msg); }); };

  // Getters and setters for Sass_Warning
  const char* ADDCALL sass_warning_get_message(struct SassValue* v) { return getWarning(v)->message().c_str(); };
  void ADDCALL sass_warning_set_message(struct SassValue* v, const char* msg) { capiGuardVoid(__func__, [&]() { getWarning(v)->message(msg); }); };


  /////////////////////////////////////////////////////////////////////////
  // Constructor functions for all value types
  /////////////////////////////////////////////////////////////////////////

  struct SassValue* ADDCALL sass_make_boolean(bool state)
  {
    return capiGuard<struct SassValue*>(__func__, nullptr, [&]() {
      return newSassValue(SASS_MEMORY_NEW(
        Boolean, SourceSpan::internal32("sass://boolean"), state)); });
  }

  struct SassValue* ADDCALL sass_make_number(double value, const char* unit)
  {
    return capiGuard<struct SassValue*>(__func__, nullptr, [&]() {
      return newSassValue(SASS_MEMORY_NEW(
        Number, SourceSpan::internal32("sass://number"), value, unit ? unit : "")); });
  }

  struct SassValue* ADDCALL sass_make_color(double r, double g, double b, double a)
  {
    return capiGuard<struct SassValue*>(__func__, nullptr, [&]() {
      return newSassValue(Color::rgb(SourceSpan::internal32("sass://color"), r, g, b, a)); });
  }

  struct SassValue* ADDCALL sass_make_string(const char* value, bool is_quoted)
  {
    return capiGuard<struct SassValue*>(__func__, nullptr, [&]() {
      return newSassValue(SASS_MEMORY_NEW(
        String, SourceSpan::internal32("sass://string"), value, is_quoted)); });
  }

  struct SassValue* ADDCALL sass_make_list(SassSeparator sep, bool is_bracketed)
  {
    // Invalid values fall back to an undetermined separator
    if (!capiEnumInRange(sep, SASS_COMMA, SASS_UNDEF)) sep = SASS_UNDEF;
    return capiGuard<struct SassValue*>(__func__, nullptr, [&]() {
      return newSassValue(SASS_MEMORY_NEW(
        List, SourceSpan::internal32("sass://list"), {}, sep, is_bracketed)); });
  }

  struct SassValue* ADDCALL sass_make_map(void)
  {
    return capiGuard<struct SassValue*>(__func__, nullptr, [&]() {
      return newSassValue(SASS_MEMORY_NEW(
        Map, SourceSpan::internal32("sass://map"))); });
  }

  struct SassValue* ADDCALL sass_make_null(void)
  {
    return capiGuard<struct SassValue*>(__func__, nullptr, [&]() {
      return newSassValue(SASS_MEMORY_NEW(
        Null, SourceSpan::internal32("sass://null"))); });
  }

  struct SassValue* ADDCALL sass_make_error(const char* msg)
  {
    return capiGuard<struct SassValue*>(__func__, nullptr, [&]() {
      return newSassValue(SASS_MEMORY_NEW(
        CustomError, SourceSpan::internal32("sass://error"), msg)); });
  }

  struct SassValue* ADDCALL sass_make_warning(const char* msg)
  {
    return capiGuard<struct SassValue*>(__func__, nullptr, [&]() {
      return newSassValue(SASS_MEMORY_NEW(
        CustomWarning, SourceSpan::internal32("sass://warning"), msg)); });
  }

  /////////////////////////////////////////////////////////////////////////
  // Decrease reference counter and eventually free memory.
  // Will free all associated sass values for maps or lists.
  /////////////////////////////////////////////////////////////////////////

  void ADDCALL sass_delete_value(struct SassValue* value)
  {
    if (value == nullptr) return;
    Value* val = getValue(value);
    // Never underflow (e.g. deleting a borrowed value twice)
    if (val->refcount == 0) return;
    // Release the reference owned by the caller. Values still referenced
    // elsewhere (e.g. added to a list or map) are not destroyed.
    if (--val->refcount == 0) RefCounted::release(val);
  }

  /////////////////////////////////////////////////////////////////////////
  // Make a deep cloned copy of the given sass value
  /////////////////////////////////////////////////////////////////////////

  struct SassValue* ADDCALL sass_clone_value(struct SassValue* value)
  {
    return capiGuard<struct SassValue*>(__func__, nullptr, [&]() {
      // Hold the copy, so it is released if cloning the children throws
      ValueObj copy = getValue(value)->copy(SASS_MEMORY_POS_VOID);
      copy->cloneChildren(SASS_MEMORY_POS_VOID);
      return newSassValue(copy); });
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // On failure (e.g. too deeply nested values) returns an error value
  struct SassValue* ADDCALL sass_value_stringify(struct SassValue* value, bool compressed, int precision)
  {
    try {
      Value* val = getValue(value);
      sass::string str(val->inspect(precision));
      return sass_make_string(str.c_str(), true);
    }
    catch (std::exception& e) { return sass_make_error(e.what()); }
    catch (...) { return sass_make_error("unknown"); }
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  struct SassValue* ADDCALL sass_value_op(SassOperator op, struct SassValue* left, struct SassValue* right)
  {

    try {
      // Must be within the try block, as no exception
      // must escape through the C-API (e.g. bad_alloc)
      Logger logger;
      SourceSpan pstate;
      Sass::ValueObj copy;
      Value* lhs = getValue(left);
      Value* rhs = getValue(right);
      switch (op) {
        // Return a new reference like all other operations (caller deletes it)
        case SassOperator::OR:  return newSassValue(lhs->isTruthy() ? lhs : rhs);
        case SassOperator::AND: return newSassValue(lhs->isTruthy() ? rhs : lhs);
        case SassOperator::ADD: copy = lhs->plus(rhs, logger, pstate); break;
        case SassOperator::SUB: copy = lhs->minus(rhs, logger, pstate); break;
        case SassOperator::MUL: copy = lhs->times(rhs, logger, pstate); break;
        case SassOperator::DIV: copy = lhs->dividedBy(rhs, logger, pstate); break;
        case SassOperator::MOD: copy = lhs->modulo(rhs, logger, pstate); break;
        case SassOperator::EQ:  return sass_make_boolean(PtrObjEqualityFn(rhs, lhs));
        case SassOperator::NEQ: return sass_make_boolean(!PtrObjEqualityFn(rhs, lhs));
        case SassOperator::GT:  return sass_make_boolean(lhs->greaterThan(rhs, logger, pstate));
        case SassOperator::GTE: return sass_make_boolean(lhs->greaterThanOrEquals(rhs, logger, pstate));
        case SassOperator::LT:  return sass_make_boolean(lhs->lessThan(rhs, logger, pstate));
        case SassOperator::LTE: return sass_make_boolean(lhs->lessThanOrEquals(rhs, logger, pstate));
        // Assignment and IE's special equals syntax are not value operations.
        case SassOperator::ASSIGN:
        case SassOperator::IESEQ:
        default: throw Exception::SassScriptException("Operation not implemented.", logger, pstate);
      }
      copy->refcount += 1;
      return copy->wrap();
    }
    // simply pass the error message back to the caller for now
    catch (std::bad_alloc&) { return sass_make_error("memory exhausted"); }
    catch (std::exception & e) { return sass_make_error(e.what()); }
    catch (sass::string & e) { return sass_make_error(e.c_str()); }
    catch (const char* e) { return sass_make_error(e); }
    catch (...) { return sass_make_error("unknown"); }

  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

}
