/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
// Subclass of inspect, specializing in outputting valid css
/*****************************************************************************/
#ifndef SASS_CSSIZE_HPP
#define SASS_CSSIZE_HPP

#include "inspect.hpp"

namespace Sass {

  class Cssize : public Inspect {

  public:

    virtual ~Cssize() {}

  public:

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

    Cssize(
      OutputOptions& opt) :
      Inspect(opt)
    {}

    // The inherited inspector owns a noncopyable output buffer.
    Cssize(const Cssize&) = delete;
    Cssize& operator=(const Cssize&) = delete;

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

    void visitFunction(Function*) override;
    void visitMixin(Mixin*) override;
    void visitModuleRef(ModuleRef*) override;
    void visitNumber(Number*) override;
    void visitList(List*) override;
    void visitMap(Map*) override;

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

  };

}

#endif
