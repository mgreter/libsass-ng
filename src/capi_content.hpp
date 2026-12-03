/* SPDX-License-Identifier: MIT */
#ifndef SASS_CAPI_CONTENT_HPP
#define SASS_CAPI_CONTENT_HPP
#include <sass/base.h>
#include <cstring>
#include <limits>

namespace Sass {
  inline SassContentStatus copyContent(const char* data, size_t length, char** out) {
    *out = NULL;
    if (!data) return length ? SASS_CONTENT_INVALID_ARGUMENT : SASS_CONTENT_OK;
    if (length == std::numeric_limits<size_t>::max()) return SASS_CONTENT_OUT_OF_MEMORY;
    // Downstream import/value storage is NUL-terminated; reject, never truncate.
    if (std::memchr(data, 0, length)) return SASS_CONTENT_EMBEDDED_NUL;
    char* copy = static_cast<char*>(sass_alloc_memory(length + 1));
    if (!copy) return SASS_CONTENT_OUT_OF_MEMORY;
    if (length) std::memcpy(copy, data, length);
    copy[length] = 0; *out = copy;
    return SASS_CONTENT_OK;
  }
  // Caller invokes this only after success, with the original buffer and cookie.
  inline void releaseContent(SassBuffer buffer) {
    if (!buffer.bytes) return;
    if (buffer.release) buffer.release(buffer.release_cookie, buffer.bytes, buffer.length);
    else sass_free_memory(buffer.bytes);
  }
}
#endif
