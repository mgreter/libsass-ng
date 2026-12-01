/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#ifndef SASS_PARSER_BASE_HPP
#define SASS_PARSER_BASE_HPP

// sass.hpp must go before all system headers
// to get the __EXTENSIONS__ fix on Solaris.
#include "capi_sass.hpp"

#include <utility>

#include "parser.hpp"

namespace Sass {

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  class BaseParser : public Parser
  {
  public:

    // Value constructor
    BaseParser(
      Compiler& context,
      SourceDataObj source) :
      Parser(context, std::move(source))
    {}
    BaseParser(const BaseParser&) = default;
    BaseParser(BaseParser&&) = default;
    // The inherited parser context cannot be rebound.
    BaseParser& operator=(const BaseParser&) = delete;
    BaseParser& operator=(BaseParser&&) = delete;

  };

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

}

#endif
