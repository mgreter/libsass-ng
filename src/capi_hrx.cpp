/* SPDX-License-Identifier: MIT */
#include <sass/hrx.h>
#include <exception>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <vector>

namespace {
struct Entry {
  std::string path;
  std::string content;
  bool directory;
};

/* Reject overlong sequences, surrogates, and code points beyond U+10FFFF. */
size_t invalid_utf8(const std::string& text)
{
  const size_t n = text.size();
  for (size_t i = 0; i < n;) {
    unsigned char c = static_cast<unsigned char>(text[i]);
    if (c < 0x80) { ++i; continue; }
    size_t count = c >= 0xc2 && c <= 0xdf ? 2 :
                   c >= 0xe0 && c <= 0xef ? 3 :
                   c >= 0xf0 && c <= 0xf4 ? 4 : 0;
    if (!count || count > n - i) return i;
    const unsigned char second = static_cast<unsigned char>(text[i + 1]);
    if ((second & 0xc0) != 0x80 ||
        (c == 0xe0 && second < 0xa0) || (c == 0xed && second >= 0xa0) ||
        (c == 0xf0 && second < 0x90) || (c == 0xf4 && second >= 0x90)) return i;
    for (size_t j = 2; j < count; ++j)
      if ((static_cast<unsigned char>(text[i + j]) & 0xc0) != 0x80) return i;
    i += count;
  }
  return n;
}

bool valid_path(const std::string& path)
{
  if (path.empty() || path[0] == ' ') return false;
  size_t start = 0;
  for (size_t i = 0; i <= path.size(); ++i) {
    if (i == path.size() || path[i] == '/') {
      if (i == start || (i - start == 1 && path[start] == '.') ||
          (i - start == 2 && path[start] == '.' && path[start + 1] == '.')) return false;
      start = i + 1;
    } else {
      unsigned char c = static_cast<unsigned char>(path[i]);
      if (c < 0x20 || c == 0x7f || c == ':' || c == '\\') return false;
    }
  }
  return true;
}

bool descendant(const std::string& child, const std::string& parent)
{
  return child.size() > parent.size() && child.compare(0, parent.size(), parent) == 0 &&
         child[parent.size()] == '/';
}
}

struct HrxWarning { std::string path; size_t offset; };
struct SassHrx { std::vector<Entry> entries; std::vector<HrxWarning> warnings; };

extern "C" {
/* Append a validated entry. */
enum SassHrxStatus ADDCALL sass_hrx_add(struct SassHrx* archive, const char* path,
  bool directory, const char* content, size_t length)
{
  if (!archive || !path || (!content && length) || (directory && (content || length)))
    return SASS_HRX_INVALID_ARGUMENT;
  try {
    Entry entry;
    entry.path = path;
    entry.directory = directory;
    if (!directory) entry.content.assign(content ? content : "", length);
    if (invalid_utf8(entry.path) != entry.path.size() ||
        invalid_utf8(entry.content) != entry.content.size()) return SASS_HRX_INVALID_UTF8;
    if (!valid_path(entry.path)) return SASS_HRX_INVALID_ARCHIVE;
    for (size_t j = 0; j < archive->entries.size(); ++j) {
      const Entry& other = archive->entries[j];
      if (entry.path == other.path || (!other.directory && descendant(entry.path, other.path)) ||
          (!entry.directory && descendant(other.path, entry.path))) return SASS_HRX_INVALID_ARCHIVE;
    }
    archive->entries.push_back(entry);
    return SASS_HRX_OK;
  } catch (const std::bad_alloc&) { return SASS_HRX_OUT_OF_MEMORY; }
    catch (const std::exception&) { return SASS_HRX_INTERNAL_ERROR; }
    catch (...) { return SASS_HRX_INTERNAL_ERROR; }
}

/* Serialize an archive into an owned buffer. */
enum SassHrxStatus ADDCALL sass_hrx_serialize(const struct SassHrx* archive,
  char** data, size_t* length)
{
  if (data) *data = NULL;
  if (length) *length = 0;
  if (!archive || !data || !length) return SASS_HRX_INVALID_ARGUMENT;
  try {
    size_t equals = 3;
    for (size_t i = 0; i < archive->entries.size(); ++i) {
      const std::string& content = archive->entries[i].content;
      for (size_t pos = 0; pos < content.size();) {
        if (content[pos] == '<') {
          size_t end = pos + 1;
          while (end < content.size() && content[end] == '=') ++end;
          if (end < content.size() && content[end] == '>' && end - pos >= equals)
            equals = end - pos;
        }
        size_t newline = content.find('\n', pos);
        if (newline == std::string::npos) break;
        pos = newline + 1;
      }
    }
    std::string boundary = "<" + std::string(equals, '=') + ">";
    std::string result;
    for (size_t i = 0; i < archive->entries.size(); ++i) {
      const Entry& entry = archive->entries[i];
      result += boundary;
      result += ' ';
      result += entry.path;
      if (entry.directory) result += '/';
      result += '\n';
      if (!entry.directory) {
        result += entry.content;
        if (i + 1 < archive->entries.size() && !entry.content.empty()) result += '\n';
      }
    }
    char* buffer = static_cast<char*>(sass_alloc_memory(result.size() + 1));
    if (!buffer) return SASS_HRX_OUT_OF_MEMORY;
    std::memcpy(buffer, result.c_str(), result.size() + 1);
    *data = buffer;
    *length = result.size();
    return SASS_HRX_OK;
  } catch (const std::bad_alloc&) { return SASS_HRX_OUT_OF_MEMORY; }
    catch (const std::exception&) { return SASS_HRX_INTERNAL_ERROR; }
    catch (...) { return SASS_HRX_INTERNAL_ERROR; }
}

/* Parse HRX text into an owned archive. */
enum SassHrxStatus ADDCALL sass_hrx_parse(const char* data, size_t length,
  struct SassHrx** archive, size_t* error_offset)
{
  if (error_offset) *error_offset = 0;
  if (!archive) return SASS_HRX_INVALID_ARGUMENT;
  *archive = NULL;
  if (!data && length) return SASS_HRX_INVALID_ARGUMENT;
  try {
    const std::string text(data ? data : "", length);
    size_t bad = invalid_utf8(text);
    if (bad != text.size()) {
      if (error_offset) *error_offset = bad;
      return SASS_HRX_INVALID_UTF8;
    }
    std::unique_ptr<SassHrx> result(new SassHrx);
    if (text.empty()) { *archive = result.release(); return SASS_HRX_OK; }
    size_t i = 0;
    if (text[i++] != '<') return SASS_HRX_INVALID_ARCHIVE;
    const size_t equals = i;
    while (i < text.size() && text[i] == '=') ++i;
    if (i == equals || i == text.size() || text[i] != '>') return SASS_HRX_INVALID_ARCHIVE;
    const std::string boundary = text.substr(0, ++i);
    size_t pos = 0;
    while (pos < text.size()) {
      if (text.compare(pos, boundary.size(), boundary) != 0) {
        if (error_offset) *error_offset = pos;
        return SASS_HRX_INVALID_ARCHIVE;
      }
      size_t header = pos + boundary.size();
      size_t line_end = text.find('\n', header);
      if (line_end == std::string::npos) {
        if (error_offset) *error_offset = header;
        return SASS_HRX_INVALID_ARCHIVE;
      }
      bool comment = header == line_end;
      if (!comment && text[header] != ' ') {
        if (error_offset) *error_offset = header;
        return SASS_HRX_INVALID_ARCHIVE;
      }
      while (header < line_end && text[header] == ' ') ++header;
      if (!comment && header == line_end) {
        if (error_offset) *error_offset = header;
        return SASS_HRX_INVALID_ARCHIVE;
      }
      Entry entry;
      entry.directory = false;
      size_t duplicate = result->entries.size();
      if (!comment) {
        entry.path = text.substr(header, line_end - header);
        if (!entry.path.empty() && entry.path[entry.path.size() - 1] == '/') {
          entry.directory = true;
          entry.path.erase(entry.path.size() - 1);
        }
        if (!valid_path(entry.path)) {
          if (error_offset) *error_offset = header;
          return SASS_HRX_INVALID_ARCHIVE;
        }
        for (size_t j = 0; j < result->entries.size(); ++j) {
          const Entry& other = result->entries[j];
          if (entry.path == other.path) duplicate = j;
          else if ((!other.directory && descendant(entry.path, other.path)) ||
                   (!entry.directory && descendant(other.path, entry.path))) {
            if (error_offset) *error_offset = header;
            return SASS_HRX_INVALID_ARCHIVE;
          }
        }
      }
      size_t body = line_end + 1;
      size_t next = body;
      while (next < text.size()) {
        if ((next == body || text[next - 1] == '\n') &&
            text.compare(next, boundary.size(), boundary) == 0) break;
        size_t newline = text.find('\n', next);
        if (newline == std::string::npos) { next = text.size(); break; }
        next = newline + 1;
      }
      size_t end = next;
      if (next < text.size() && end > body) --end;
      if (!comment) {
        if (entry.directory) {
          for (size_t j = body; j < next; ++j) if (text[j] != '\n') {
            if (error_offset) *error_offset = j;
            return SASS_HRX_INVALID_ARCHIVE;
          }
        } else entry.content.assign(text, body, end - body);
        if (duplicate != result->entries.size()) {
          HrxWarning warning = { entry.path, header };
          result->warnings.push_back(warning);
          result->entries[duplicate] = entry;
        } else result->entries.push_back(entry);
      }
      pos = next;
    }
    *archive = result.release();
    return SASS_HRX_OK;
  } catch (const std::bad_alloc&) {
    return SASS_HRX_OUT_OF_MEMORY;
  } catch (const std::exception&) {
    return SASS_HRX_INTERNAL_ERROR;
  } catch (...) {
    return SASS_HRX_INTERNAL_ERROR;
  }
}

/* Explicit ownership variants consume input eagerly, as the legacy APIs do. */
/* Parse copy input. */
enum SassHrxStatus ADDCALL sass_hrx_parse_copy(const char* data, size_t length,
  struct SassHrx** archive, size_t* error_offset)
{ return sass_hrx_parse(data, length, archive, error_offset); }

/* Parse borrow input. */
enum SassHrxStatus ADDCALL sass_hrx_parse_borrow(const char* data, size_t length,
  struct SassHrx** archive, size_t* error_offset)
{ return sass_hrx_parse(data, length, archive, error_offset); }

static void release_content(struct SassBuffer buffer)
{
  if (!buffer.bytes) return;
  if (buffer.release) buffer.release(buffer.release_cookie, buffer.bytes, buffer.length);
  else sass_free_memory(buffer.bytes);
}

/* Parse take input. */
enum SassHrxStatus ADDCALL sass_hrx_parse_take(struct SassBuffer buffer,
  struct SassHrx** archive, size_t* error_offset)
{
  enum SassHrxStatus status = sass_hrx_parse(buffer.bytes, buffer.length, archive, error_offset);
  if (status == SASS_HRX_OK) release_content(buffer);
  return status;
}

/* Add copy input. */
enum SassHrxStatus ADDCALL sass_hrx_add_copy(struct SassHrx* archive,
  const char* path, bool directory, const char* content, size_t length)
{ return sass_hrx_add(archive, path, directory, content, length); }

/* Add borrow input. */
enum SassHrxStatus ADDCALL sass_hrx_add_borrow(struct SassHrx* archive,
  const char* path, bool directory, const char* content, size_t length)
{ return sass_hrx_add(archive, path, directory, content, length); }

/* Add take input. */
enum SassHrxStatus ADDCALL sass_hrx_add_take(struct SassHrx* archive,
  const char* path, bool directory, struct SassBuffer content)
{
  enum SassHrxStatus status = sass_hrx_add(archive, path, directory, content.bytes, content.length);
  if (status == SASS_HRX_OK) release_content(content);
  return status;
}

/* Release the owned object. */
void ADDCALL sass_hrx_delete(struct SassHrx* archive) { delete archive; }
/* Return the number of duplicate-path warnings. */
size_t ADDCALL sass_hrx_get_warning_count(const struct SassHrx* archive)
{ return archive ? archive->warnings.size() : 0; }
/* Return the borrowed path of a duplicate warning. */
const char* ADDCALL sass_hrx_get_warning_path(const struct SassHrx* archive, size_t index)
{ return archive && index < archive->warnings.size() ? archive->warnings[index].path.c_str() : NULL; }
/* Return the input byte offset of a duplicate warning. */
size_t ADDCALL sass_hrx_get_warning_offset(const struct SassHrx* archive, size_t index)
{ return archive && index < archive->warnings.size() ? archive->warnings[index].offset : 0; }
/* Return a static description of the status. */
const char* ADDCALL sass_hrx_get_status_message(enum SassHrxStatus status)
{
  switch (status) {
    case SASS_HRX_OK: return "success";
    case SASS_HRX_INVALID_ARGUMENT: return "invalid argument";
    case SASS_HRX_INVALID_UTF8: return "invalid UTF-8";
    case SASS_HRX_INVALID_ARCHIVE: return "invalid HRX archive";
    case SASS_HRX_OUT_OF_MEMORY: return "out of memory";
    case SASS_HRX_INTERNAL_ERROR: return "internal error";
    default: return "unknown HRX status";
  }
}
/* Return the number of archive entries. */
size_t ADDCALL sass_hrx_get_count(const struct SassHrx* archive) { return archive ? archive->entries.size() : 0; }
/* Return the borrowed path of an entry. */
const char* ADDCALL sass_hrx_get_path(const struct SassHrx* archive, size_t index)
{ return archive && index < archive->entries.size() ? archive->entries[index].path.c_str() : NULL; }
/* Return whether an entry is a directory. */
bool ADDCALL sass_hrx_get_is_directory(const struct SassHrx* archive, size_t index)
{ return archive && index < archive->entries.size() && archive->entries[index].directory; }
/* Return borrowed file bytes and their length. */
const char* ADDCALL sass_hrx_get_content(const struct SassHrx* archive, size_t index, size_t* length)
{
  if (length) *length = 0;
  if (!archive || index >= archive->entries.size() || archive->entries[index].directory) return NULL;
  if (length) *length = archive->entries[index].content.size();
  return archive->entries[index].content.c_str();
}
}
