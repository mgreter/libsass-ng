/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#ifndef SASS_OUTPUT_HPP
#define SASS_OUTPUT_HPP

// sass.hpp must go before all system headers
// to get the __EXTENSIONS__ fix on Solaris.
#include "capi_sass.hpp"

#include "cssize.hpp"

namespace Sass {

  // Output is responsible to hoist imports and comments correctly.
  // We want comments occurring before an import to be hoisted with it.
  // Also applies to rules hoisted down due to imports being hoisted up.
  // We want to preserve comments occurring before important blocks.
  class Output : public Cssize
  {
    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

  protected:

    // The parsed charset
    sass::string charset;

    // Hoist imports and their comments in the whole document.
    // This shuffles imports in the middle of a file to the top.
    CssNodeVector imports;

    // Flag if comments should be queued for hoisting.
    // This is typically only allowed on the root level.
    bool hoistComments = true;

    // The comments we queued up so far
    // Flush/process once we know what to do
    sass::vector<CssCommentObj> comments;
    // Whether each queued comment is a trailing comment
    sass::vector<bool> commentsTrailing;

    // Helper function to append comment to output
    void printCssComment(CssComment* comment, bool trailing);

    // Flushes all queued comments to output
    // Also resets and clears the queue
    void flushCssComments();

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

  public:

    // Value constructor
    Output(OutputOptions& opt);
    Output(const Output&) = delete;
    Output& operator=(const Output&) = delete;
    Output(Output&&) = delete;
    Output& operator=(Output&&) = delete;

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

    // Return buffer to compiler
    OutputBuffer getBuffer(void);

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

    void visitCssRoot(CssRoot*) override;
    void visitCssImport(CssImport*) override;
    void visitCssComment(CssComment*) override;
    void visitCssMediaRule(CssMediaRule*) override;

    void visitCssAtRule(CssAtRule*) override;
    void visitCssStyleRule(CssStyleRule*) override;
    void visitCssSupportsRule(CssSupportsRule*) override;

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

    void visitMap(Map* value) override;
    void visitString(String* value) override;

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

  };

}

#endif
