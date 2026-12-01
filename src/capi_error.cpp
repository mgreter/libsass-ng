/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#include "capi_error.hpp"
#include "capi_guard.hpp"

#include <sstream>
#include "json.hpp"
#include "utf8/checked.h"
#include "string_utils.hpp"

using namespace Sass;

// Create error formatted as serialized json.
// You must free the data returned from here.
// You must do so by using `sass_free_c_string`
char* SassError::getJson(bool include_sources) const
{

  // Create json root object
  JsonNodeOwner json(json_mkobject());

  // Attach all stack traces
  if (traces.size() > 0) {
    JsonNode* json_traces = json_append_owned_member(
      json.get(), "traces", JsonNodeOwner(json_mkarray()));
    for (const Traced& trace : traces) {
      JsonNode* json_trace = json_mkobject();
      json_append_element(json_traces, json_trace);
      const SourceSpan& pstate(trace.getPstate());
      json_append_owned_member(json_trace, "file", JsonNodeOwner(json_mkstring(pstate.getAbsPath())));
      json_append_owned_member(json_trace, "line", JsonNodeOwner(json_mknumber((double)(pstate.getLine()))));
      json_append_owned_member(json_trace, "column", JsonNodeOwner(json_mknumber((double)(pstate.getColumn()))));
      if (include_sources) json_append_owned_member(json_trace, "source", JsonNodeOwner(json_mkstring(pstate.getContent())));
    }
  }

  // Attach the generic error reporting items
  json_append_owned_member(json.get(), "status", JsonNodeOwner(json_mknumber(status)));
  json_append_owned_member(json.get(), "error", JsonNodeOwner(json_mkstring(what.c_str())));
  json_append_owned_member(json.get(), "formatted", JsonNodeOwner(json_mkstring(formatted.c_str())));

  char* serialized = nullptr;
  // Stringification may fail for strange reason
  try { serialized = json_stringify(json.get(), "  "); }
  // If it fails at least return a valid json with special status 9999
  catch (...) { serialized = sass_copy_c_string("{\"status\":9999}"); }

  // Return new memory
  return serialized;

}
// EO SassError::getJson

// Write error style-sheet so errors are shown
// in the browser if the stylesheet is loaded.
void SassError::writeCss(std::ostream& css) const
{
  // Create a copy to replace chars
  sass::string comment(formatted);
  StringUtils::makeRightTrimmed(comment);

  // Remove ANSI color codes
  // Strips CSI sequences (ESC '[' params final-byte), e.g.
  // "\x1B[1;31m"; a lone or truncated ESC is removed on its own.
  size_t found = comment.find_first_of("\x1B");
  while (found != std::string::npos) {
    size_t end = found + 1;
    if (end < comment.size() && comment[end] == '[') {
      size_t pos = end + 1;
      // Parameter and intermediate bytes (0x20-0x3F)
      while (pos < comment.size() &&
        comment[pos] >= 0x20 && comment[pos] <= 0x3F) pos += 1;
      // Final byte (0x40-0x7E) terminates the sequence
      if (pos < comment.size() &&
        comment[pos] >= 0x40 && comment[pos] <= 0x7E) end = pos + 1;
    }
    comment.erase(found, end - found);
    found = comment.find_first_of("\x1B", found);
  }

  // Create copy for content escape
  sass::string content(comment);

  // Sanitize comment closer with unicode
  // Replaces the slash of every "*/" with U+2215 (division slash)
  found = comment.find_first_of("/");
  while (found != std::string::npos) {
    if (found != 0 && comment[found - 1] == '*') {
      comment.replace(found, 1, "\xE2\x88\x95");
      found += 3; // skip the inserted bytes
    }
    else {
      found += 1;
    }
    found = comment.find_first_of("/", found);
  }
  // Prefix each line with another star
  found = comment.find_first_of("\n");
  while (found != std::string::npos) {
    comment.replace(found, 1, "\n * ");
    found = comment.find_first_of("\n", found + 1);
  }
  // Add a css comment with the error
  css << "/* " << comment << "\n */\n";

  // Escape all existing backslashes
  found = content.find_first_of("\\");
  while (found != std::string::npos) {
    content.replace(found, 1, "\\\\");
    found = content.find_first_of("\\", found + 2);
  }
  // Escape all quotes to paste into content
  found = content.find_first_of("\"");
  while (found != std::string::npos) {
    content.replace(found, 1, "\\\"");
    found = content.find_first_of("\"", found + 2);
  }
  // Escape newlines with css escapes
  found = content.find_first_of("\n");
  while (found != std::string::npos) {
    content.replace(found, 1, "\\a ");
    found = content.find_first_of("\n", found + 2);
  }

  // Create body style-rule to show error in UA
  css << "body::before{\n";
  css << "  font-family: \"Source Code Pro\", \"SF Mono\", Monaco, Inconsolata, \"Fira Mono\",\n";
  css << "      \"Droid Sans Mono\", monospace, monospace;\n";
  css << "  white-space: pre;\n";
  css << "  display: block; \n";
  css << "  padding: 1em; \n";
  css << "  margin-bottom: 1em; \n";
  css << "  border-bottom: 2px solid black; \n";
  css << "  content: \"";

  // Print the escaped content now, code-point by code-point
  auto cur = content.begin();
  auto end = content.end();
  while (cur != end) {
    uint32_t cp = 0;
    // Messages may contain invalid utf8 (e.g. from a custom function
    // error). Write U+FFFD for an offending byte instead of throwing:
    // throwing here left the error css file truncated inside the string
    // and replaced the original error with "Invalid UTF-8".
    // `utf8::next` restores the iterator on failure, so skip one byte.
    try { cp = utf8::next(cur, end); }
    catch (const utf8::exception&) { cp = 0xFFFD; ++cur; }
    if (cp >= 0x20 && cp < 0x7F) {
      // Just pass the char
      css << (char)cp;
    }
    else {
      // Write css unicode escape sequence
      // Must be followed by trailing space!
      css << "\\" << std::hex << cp << " ";
    }
  }
  css << "\"\n" << "}\n";
}
// EO SassError::writeCss

// Getter for error status as css
// In order to show error in browser.
char* SassError::getCss() const
{
  sass::ostream css;
  writeCss(css);
  return sass_copy_string(css.str());
}
// EO SassError::getCss

#ifdef __cplusplus
extern "C" {
#endif

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  using namespace Sass;

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Error related getters (use after compiler was rendered)
  int ADDCALL sass_error_get_status(const struct SassError* error) { return error->status; }

  // Getter for plain error message (use after compiler was rendered).
  const char* ADDCALL sass_error_get_string(const struct SassError* error) { return error->what.c_str(); }

  // Getter for error status as css (In order to show error in browser).
  // Memory returned by this function must be freed via `sass_free_c_string`.
  // Returns nullptr on failure (e.g. invalid utf8 in message, out of memory).
  char* ADDCALL sass_error_get_css(const struct SassError* error)
  {
    return capiGuard<char*>(__func__, nullptr,
      [&]() { return error->getCss(); });
  }

  // Getter for error status as json object (Useful to pass to downstream).
  // Memory returned by this function must be freed via `sass_free_c_string`.
  // Returns nullptr on failure (e.g. out of memory).
  char* ADDCALL sass_error_get_json(const struct SassError* error)
  {
    return capiGuard<char*>(__func__, nullptr,
      [&]() { return error->getJson(true); });
  }

  // Getter for formatted error message. According to logger style this
  // may be in unicode and may contain ANSI escape codes for colors.
  const char* ADDCALL sass_error_get_formatted(const struct SassError* error) { return error->formatted.c_str(); }

  // Getter for line position where error occurred (starts from 1).
  size_t ADDCALL sass_error_get_line(const struct SassError* error)
  {
    if (error->traces.empty()) return 0;
    return error->traces.back().getPstate().getLine();
  }

  // Getter for column position where error occurred (starts from 1).
  size_t ADDCALL sass_error_get_column(const struct SassError* error)
  {
    if (error->traces.empty()) return 0;
    return error->traces.back().getPstate().getColumn();
  }

  // Getter for source content referenced in line and column.
  const char* ADDCALL sass_error_get_content(const struct SassError* error)
  {
    if (error->traces.empty()) return 0;
    return error->traces.back().getPstate().getContent();
  }

  // Getter for path where the error occurred.
  const char* ADDCALL sass_error_get_path(const struct SassError* error)
  {
    if (error->traces.empty()) return nullptr;
    return error->traces.back().getPstate().getAbsPath();
  }

  // Getter for number of traces attached to error object.
  size_t ADDCALL sass_error_count_traces(const struct SassError* error)
  {
    return error->traces.size();
  }

  // Getter for last trace (or nullptr if none are available).
  const struct SassTrace* ADDCALL sass_error_last_trace(const struct SassError* error)
  {
    if (error->traces.empty()) return nullptr;
    return error->traces.back().wrap();
  }

  // Getter for nth trace (or nullptr if `n` is invalid).
  const struct SassTrace* ADDCALL sass_error_get_trace(const struct SassError* error, size_t i)
  {
    if (i >= error->traces.size()) return nullptr;
    return error->traces[i].wrap();
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

#ifdef __cplusplus
} // __cplusplus defined.
#endif
