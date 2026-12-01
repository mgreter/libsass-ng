/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#ifndef SASS_STRING_UTILS_HPP
#define SASS_STRING_UTILS_HPP

// sass.hpp must go before all system headers
// to get the  __EXTENSIONS__ fix on Solaris.
#include "capi_sass.hpp"
#include "shim/string_view.hpp"

namespace Sass {
  namespace StringUtils {

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

    // Check if `str` starts with `prefix` (which is of given `len`)
    // Use this when `prefix` to check is static and known at compile time
    bool startsWith(sass::string_view str, const char* prefix, size_t len);

    // Check if `str` starts with `prefix` (with unknown length at compile time)
    bool startsWith(sass::string_view str, sass::string_view prefix);

    // Check if `str` ends with `prefix` (which is of given `len`)
    // Use this when `prefix` to check is static and known at compile time
    bool endsWith(sass::string_view str, const char* suffix, size_t len);

    // Check if `str` ends with `prefix` (with unknown length at compile time)
    bool endsWith(sass::string_view str, sass::string_view suffix);

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

    // Check if `str` starts with `prefix` (which is of given `len`)
    // Use this when `prefix` to check is static and known at compile time
    bool startsWithIgnoreCase(sass::string_view str, const char* prefix, size_t len);

    // Check if `str` starts with `prefix` (with unknown length at compile time)
    bool startsWithIgnoreCase(sass::string_view str, sass::string_view prefix);

    // Check if `str` ends with `prefix` (which is of given `len`)
    // Use this when `prefix` to check is static and known at compile time
    bool endsWithIgnoreCase(sass::string_view str, const char* suffix, size_t len);

    // Check if `str` ends with `prefix` (with unknown length at compile time)
    bool endsWithIgnoreCase(sass::string_view str, sass::string_view suffix);

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

    // Check if `a` equals to `b` (which is of given `len`)
    // Use this when `b` to check is static and known at compile time
    // Note: No unicode case sensitivity rules are implemented
    bool equalsIgnoreCase(sass::string_view a, const char* b, size_t len);

    // Check if `a` equals to `b` (with unknown length at compile time)
    // Note: No unicode case sensitivity rules are implemented
    bool equalsIgnoreCase(sass::string_view a, sass::string_view b);

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

    // Make the passed string whitespace trimmed.
    void makeTrimmed(sass::string& str);

    // Trim the left side of passed string.
    void makeLeftTrimmed(sass::string& str);

    // Trim the right side of passed string.
    void makeRightTrimmed(sass::string& str);

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

    // Make the passed string lowercase
    // Note: No unicode case sensitivity rules are implemented
    void makeLowerCase(sass::string& str);

    // Make the passed string uppercase
    // Note: No unicode case sensitivity rules are implemented
    void makeUpperCase(sass::string& str);

    // Return new string converted to lowercase
    // Note: No unicode case sensitivity rules are implemented
    sass::string toLowerCase(const sass::string& str);

    // Return new string converted to uppercase
    // Note: No unicode case sensitivity rules are implemented
    sass::string toUpperCase(const sass::string& str);


    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

    // Check if string contains white-space only
    // Returns true if string to check is empty
    bool isWhitespaceOnly(sass::string_view str);

    // Replace all occurrences of `search` in string `str` with `replacement`.
    void replaceAll(sass::string& str, const sass::string& search, const sass::string& replacement);

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

    // Return list of strings split by `delimiter`.
    // Optionally `trim` all results (default behavior).
    sass::vector<sass::string> split(sass::string_view str, char delimiter, bool trim = true);

    // Return joined string from all passed strings, delimited by separator.
    sass::string join(const sass::vector<sass::string>& strings, const char* separator);

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

    // Returns [name] without a vendor prefix.
    // If [name] has no vendor prefix, it's returned as-is.
    sass::string unvendor(const sass::string& name);
    inline sass::string_view unvendorView(sass::string_view name)
    {
      if (name.size() < 2 || name[0] != '-' || name[1] == '-') return name;
      for (size_t i = 2; i < name.size(); ++i) {
        if (name[i] == '-') return name.substr(i + 1);
      }
      return name;
    }

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

  }
}

#endif
