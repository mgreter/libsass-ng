#ifndef SASS_CHARCONV_HPP
#define SASS_CHARCONV_HPP

#include "shim/string_view.hpp"
#include "fast_float/fast_float.h"
#include <stdexcept>

namespace sass {

  // Unlike C atoi, require a complete decimal integer and report bad input.
  inline int atoi(string_view text)
  {
    if (!text.empty() && text.front() == '+') {
      text.remove_prefix(1);
      if (!text.empty() && text.front() == '-')
        throw std::invalid_argument("Expected decimal integer");
    }
    if (text.empty()) throw std::invalid_argument("Expected decimal integer");
    int value;
    auto parsed = fast_float::from_chars(text.data(), text.data() + text.size(), value);
    if (parsed.ec == std::errc::result_out_of_range)
      throw std::out_of_range("Decimal integer out of range");
    if (parsed.ec != std::errc() || parsed.ptr != text.data() + text.size())
      throw std::invalid_argument("Expected decimal integer");
    return value;
  }

}

#endif
