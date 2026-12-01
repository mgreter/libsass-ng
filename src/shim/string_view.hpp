#ifndef SASS_STRING_VIEW_HPP
#define SASS_STRING_VIEW_HPP

#include "capi_sass.hpp"

// Keep the same implementation and allocator-aware conversions in every mode.
#if defined(nssv_CONFIG_SELECT_STRING_VIEW) && nssv_CONFIG_SELECT_STRING_VIEW != 1
#error LibSass requires the nonstd string_view implementation
#endif
#ifndef nssv_CONFIG_SELECT_STRING_VIEW
#define nssv_CONFIG_SELECT_STRING_VIEW 1
#endif
#include "nonstd/string_view.hpp"

namespace sass {
  using string_view = nonstd::string_view;
}

#endif
