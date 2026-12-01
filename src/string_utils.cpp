/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
// Bread and Butter helpers for (optimized) string operations.
// Think of all the java StringUtil classes (guava, apache, etc)
// With optimized versions to compare against static/known strings.
// Note: ignore case is only ASCII aware (no unicode rules apply)
/*****************************************************************************/
#include "string_utils.hpp"

#include "character.hpp"

#include <cstdio>
#include <cstring>

namespace Sass {

  namespace StringUtils {

    using namespace Character;

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

    // Compare two characters (ASCII) case insensitive
    // Note: No unicode case sensitivity rules are implemented
    static bool _equalsIgnoreCase(const char a, const char b) {
      return Character::characterEqualsIgnoreCase(
        static_cast<uint8_t>(a), static_cast<uint8_t>(b));
    }

    // Optimized version where we know one side is already lowercase
    // You must make sure that the first argument is already lowercase!
    // Note: No unicode case sensitivity rules are implemented
    static bool _equalsIgnoreCaseConst(const char a, const char b) {
      return static_cast<uint8_t>(a) == Character::toLowerCase(static_cast<uint8_t>(b));
    }

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

    // Check if `str` starts with `prefix` (which is of given `len`)
    // Use this when `prefix` to check is static and known at compile time
    bool startsWith(sass::string_view str, const char* prefix, size_t len) {
      if (len == 0) return true;
      return len <= str.size() && std::equal(prefix, prefix + len, str.begin());
    }

    // Check if `str` starts with `prefix` (with unknown length at compile time)
    bool startsWith(sass::string_view str, sass::string_view prefix) {
      if (prefix.empty()) return true;
      return prefix.size() <= str.size() && std::equal(prefix.begin(), prefix.end(), str.begin());
    }

    // Check if `str` ends with `prefix` (which is of given `len`)
    // Use this when `prefix` to check is static and known at compile time
    bool endsWith(sass::string_view str, const char* suffix, size_t len) {
      if (len == 0) return true;
      return len <= str.size() && std::equal(suffix, suffix + len, str.end() - len);
    }

    // Check if `str` ends with `prefix` (with unknown length at compile time)
    bool endsWith(sass::string_view str, sass::string_view suffix) {
      if (suffix.empty()) return true;
      return suffix.size() <= str.size() && std::equal(suffix.rbegin(), suffix.rend(), str.rbegin());
    }

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

    // Check if `str` starts with `prefix` (which is of given `len`)
    // Use this when `prefix` to check is static and known at compile time
    bool startsWithIgnoreCase(sass::string_view str, const char* prefix, size_t len) {
      if (len == 0) return true;
      return len <= str.size() && std::equal(prefix, prefix + len, str.begin(), _equalsIgnoreCaseConst);
    }

    // Check if `str` starts with `prefix` (with unknown length at compile time)
    bool startsWithIgnoreCase(sass::string_view str, sass::string_view prefix) {
      if (prefix.empty()) return true;
      return prefix.size() <= str.size() && std::equal(prefix.begin(), prefix.end(), str.begin(), _equalsIgnoreCase);
    }

    // Check if `str` ends with `prefix` (which is of given `len`)
    // Use this when `prefix` to check is static and known at compile time
    bool endsWithIgnoreCase(sass::string_view str, const char* suffix, size_t len) {
      if (len == 0) return true;
      return len <= str.size() && std::equal(suffix, suffix + len, str.end() - len, _equalsIgnoreCaseConst);
    }

    // Check if `str` ends with `prefix` (with unknown length at compile time)
    bool endsWithIgnoreCase(sass::string_view str, sass::string_view suffix) {
      if (suffix.empty()) return true;
      return suffix.size() <= str.size() && std::equal(suffix.rbegin(), suffix.rend(), str.rbegin(), _equalsIgnoreCase);
    }

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

    // Check if `a` equals to `b` (which is of given `len`)
    // Use this when `b` to check is static and known at compile time
    // Note: No unicode case sensitivity rules are implemented
    bool equalsIgnoreCase(sass::string_view a, const char* b, size_t len) {
      if (len == 0) return a.empty();
      return len == a.size() && std::equal(b, b + len, a.begin(), _equalsIgnoreCaseConst);
    }

    // Check if `a` equals to `b` (with unknown length at compile time)
    // Note: No unicode case sensitivity rules are implemented
    // Both sides may contain upper case letters (e.g. two media types),
    // so this must use the symmetric compare, not the `Const` variant.
    bool equalsIgnoreCase(sass::string_view a, sass::string_view b) {
      if (b.empty()) return a.empty();
      return a.size() == b.size() && std::equal(b.begin(), b.end(), a.begin(), _equalsIgnoreCase);
    }

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

    // Make the passed string whitespace trimmed
    void makeTrimmed(sass::string& str)
    {
      makeLeftTrimmed(str);
      makeRightTrimmed(str);
    }
    // EO makeTrimmed

    // Trim the left side of passed string
    void makeLeftTrimmed(sass::string& str)
    {
      if (str.begin() != str.end()) {
        auto pos = std::find_if_not(
          str.begin(), str.end(),
          Character::isWhitespace);
        str.erase(str.begin(), pos);
      }
    }
    // EO makeLeftTrimmed

    // Trim the right side of passed string
    void makeRightTrimmed(sass::string& str)
    {
      if (str.begin() != str.end()) {
        auto pos = std::find_if_not(
          str.rbegin(), str.rend(),
          Character::isWhitespace);
        str.erase(pos.base(), str.end());
      }
    }
    // EO makeRightTrimmed

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

    // Make the passed string lowercase
    // Note: No unicode case sensitivity rules are implemented
    void makeLowerCase(sass::string& str)
    {
      for (char& character : str) {
        if (character >= $A && character <= $Z)
          character |= asciiCaseBit;
      }
    }
    // EO makeLowerCase

    // Make the passed string uppercase
    // Note: No unicode case sensitivity rules are implemented
    void makeUpperCase(sass::string& str)
    {
      for (char& character : str) {
        if (character >= $a && character <= $z)
          character &= ~asciiCaseBit;
      }
    }
    // EO makeUpperCase

    // Return new string converted to lowercase
    // Note: No unicode case sensitivity rules are implemented
    sass::string toLowerCase(const sass::string& str) {
      sass::string rv(str);
      for (char& character : rv) {
        if (character >= $A && character <= $Z)
          character |= asciiCaseBit;
      }
      return rv;
    }
    // EO toLowerCase

    // Return new string converted to uppercase
    // Note: No unicode case sensitivity rules are implemented
    sass::string toUpperCase(const sass::string& str) {
      sass::string rv(str);
      for (char& character : rv) {
        if (character >= $a && character <= $z)
          character &= ~asciiCaseBit;
      }
      return rv;
    }
    // EO toUpperCase

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

    // Check if string contains white-space only
    // Returns true if string to check is empty
    bool isWhitespaceOnly(sass::string_view str)
    {
      for (const char& character : str) {
        if (!isWhitespace(static_cast<uint8_t>(character)))
          return false;
      }
      return true;
    }
    // EO isWhitespaceOnly

    // Replace all occurrences of `search` in string `str` with `replacement`.
    void replaceAll(sass::string& str,
      const sass::string& search,
      const sass::string& replacement)
    {
      size_t pos = str.find(search);
      while (pos != std::string::npos)
      {
        str.replace(pos, search.size(), replacement);
        pos = str.find(search, pos + replacement.size());
      }
    }
    // EO replaceAll

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

    // Return list of strings split by `delimiter`.
    // Optionally `trim` all results (default behavior).
    sass::vector<sass::string> split(sass::string_view str, char delimiter, bool trim)
    {
      sass::vector<sass::string> rv;
      if (trim) {
        while (!str.empty() && isWhitespace(static_cast<uint8_t>(str.front()))) str.remove_prefix(1);
        while (!str.empty() && isWhitespace(static_cast<uint8_t>(str.back()))) str.remove_suffix(1);
      }
      if (str.empty()) return rv;
      size_t start = 0;
      while (true) {
        size_t end = str.find(delimiter, start);
        sass::string_view item = str.substr(start, end - start);
        if (trim) {
          while (!item.empty() && isWhitespace(static_cast<uint8_t>(item.front()))) item.remove_prefix(1);
          while (!item.empty() && isWhitespace(static_cast<uint8_t>(item.back()))) item.remove_suffix(1);
        }
        if (!trim || !item.empty()) rv.emplace_back(item.data(), item.size());
        if (end == sass::string_view::npos) break;
        start = end + 1;
      }
      // return back
      return rv;
    }
    // EO split

    // Return joined string from all passed strings, delimited by separator.
    sass::string join(const sass::vector<sass::string>& strings, const char* separator)
    {
      switch (strings.size())
      {
      case 0:
        return "";
      case 1:
        return strings[0];
      default:
        size_t size = strings[0].size();
        size_t sep_len = ::strlen(separator);
        for (size_t i = 1, iL = strings.size(); i < iL; i++) {
          size += sep_len + strings[i].size();
        }
        sass::string os;
        os.reserve(size);
        os += strings[0];
        for (size_t i = 1, iL = strings.size(); i < iL; i++) {
          os += separator;
          os += strings[i];
        }
        return os;
      }
    }
    // EO join

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

    // Returns [name] without a vendor prefix.
    // If [name] has no vendor prefix, it's returned as-is.
    sass::string unvendor(const sass::string& name)
    {
      sass::string_view view = unvendorView(name);
      return sass::string(view.data(), view.size());
    }

    // EO unvendor

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

  }
}
