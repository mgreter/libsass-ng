/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#include "output.hpp"

#include "ast_css.hpp"
#include "ast_values.hpp"
#include "charcode.hpp"
#include "character.hpp"
#include "exceptions.hpp"

namespace Sass {

  // Import some namespaces
  using namespace Charcode;
  using namespace Character;

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Value constructor
  Output::Output(
    OutputOptions& opt) :
    Cssize(opt)
  {}

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Get the output buffer for what has been rendered.
  // This will actually invoke quite a bit under the hood.
  // First we will render the hoisted imports with comments.
  // Then we will prepend this string to the already rendered one.
  // This involves adjusting the source-map so mappings still match.
  // Note: this is less complicated than one could initially think, as
  // Note: source-maps are easy to manipulate with full lines only.
  OutputBuffer Output::getBuffer(void)
  {
    // Create an identical rendered for the hoisted part
    Inspect importInspect(outopt);

    // Render the hoisted imports with comments
    for (size_t i = 0; i < imports.size(); i++) {
      imports[i]->accept(&importInspect);
      importInspect.append_mandatory_linefeed();
    }

    // maybe omit semicolon if possible
    importInspect.finalize(wbuf.buffer.size() == 0);
    // prepend buffer on top
    prepend_output(importInspect.output());
    // flush trailing comments
    flushCssComments();

    // make sure we end with a linefeed
    if (!StringUtils::endsWith(wbuf.buffer, outopt.linefeed)) {
      // if the output is not completely empty
      if (!wbuf.buffer.empty()) append_string(outopt.linefeed);
    }

    // search for unicode char
    for (const char& chr : wbuf.buffer) {
      // skip all ASCII chars
      if (static_cast<unsigned>(chr) < 128) continue;
      // declare the charset
      if (output_style() != SASS_STYLE_COMPRESSED)
        charset = "@charset \"UTF-8\";"
        + sass::string(outopt.linefeed);
      else charset = "\xEF\xBB\xBF";
      // abort search
      break;
    }

    // add charset as first line, before comments and imports
    // adding any unicode BOM should not alter source-maps
    if (!charset.empty()) prepend_string(charset);

    // pass the buffer back
    return std::move(wbuf);
  }
  // EO getBuffer

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Helper function to append comment to output
  void Output::printCssComment(CssComment* comment, bool trailing)
  {
    // Ignore sourceMappingURL and sourceURL comments (ToDo: use regexp?).
    if (StringUtils::startsWith(comment->text(), "/*# sourceMappingURL=", 21)) return;
    else if (StringUtils::startsWith(comment->text(), "/*# sourceURL=", 14)) return;
    bool important = comment->isPreserved();
    if (output_style() == SASS_STYLE_COMPRESSED || output_style() == SASS_STYLE_COMPACT) {
      if (!important) return;
    }

    // find lowest indentation for every line
    // remove lowest indentation from every line
    // Basically move it back as much as possible
    // then add wanted indentation back to every line
/*
    if (output_style() != SASS_STYLE_COMPRESSED || important) {

      size_t id = indentation;
      // was comment on a new line or not?
      if (comment->isNewline() == false) {
        //scheduled_linefeed = false;
        append_indentation();
        // append_optional_space();
        indent_comment(comment->text());
        if (indentation == 0) {
          append_mandatory_linefeed();
        }
        else {
          append_optional_linefeed();
        }
        // append_optional_linefeed();
        // scheduled_space = false;
      }
      else {
        append_indentation();
        indent_comment(comment->text());
        if (indentation == 0) {
          append_mandatory_linefeed();
        }
        else {
          append_optional_linefeed();
        }
      }
*/
    if (output_style() != SASS_STYLE_COMPRESSED || important) {
      // Trailing comments stay on the line of the previous node
      if (trailing) {
        scheduled_linefeed = false;
        append_optional_space();
        // scheduled_space = false;
      }
      else {
        append_indentation();
      }
//      

      // Like dart-sass, continuation lines of trailing
      // comments are not prefixed with the indentation.
      size_t outer = indentation;
      if (trailing) indentation = 0;
      indent_comment(comment->text(),
        comment->pstate().getRawColumn());
      indentation = outer;
      if (indentation == 0) {
        append_mandatory_linefeed();
      }
      else {
        append_optional_linefeed();
      }

    }
  }
  // EO printCssComment

  // Flushes all queued comments to output
  // Also resets and clears the queue
  void Output::flushCssComments()
  {
    for (size_t i = 0; i < comments.size(); i++) {
      printCssComment(comments[i], commentsTrailing[i]);
    }
    comments.clear();
    commentsTrailing.clear();
  }
  // EO flushCssComments

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  void Output::visitCssImport(CssImport* imp)
  {
    if (imp->outOfOrder()) {
      //imports.insert(imports.end(),
      //  comments.begin(), comments.end());
      //imports.emplace_back(imp);
      //comments.clear();
      flushCssComments();
      Cssize::visitCssImport(imp);
    }
    else {
      // This case is possible if an `@import` within
      // an imported css file is inside a `CssStyleRule`.
      flushCssComments();
      Cssize::visitCssImport(imp);
    }
  }
  // EO visitCssImport

  void Output::visitCssRoot(CssRoot* root)
  {
    Cssize::visitCssRoot(root);
    // Flush queued comments before the emitter is finalized,
    // so a trailing comment can still stay on the last line.
    flushCssComments();
  }
  // EO visitCssRoot

  void Output::visitCssComment(CssComment* comment)
  {
    // Decide now, while we know the previous node
    bool trailing = isTrailingComment(comment, trailingPrev);
    if (hoistComments) {
      comments.emplace_back(comment);
      commentsTrailing.push_back(trailing);
    }
    else {
      printCssComment(comment, trailing);
    }
  }
  // EO visitCssComment

  void Output::visitCssStyleRule(CssStyleRule* rule)
  {
    // Prepend previous comments
    flushCssComments();
    // Never hoist nested comments
    RAII_FLAG(hoistComments, false);
    // Let inspect do its magic
    Cssize::visitCssStyleRule(rule);
  }
  // EO visitCssStyleRule

  void Output::visitCssSupportsRule(CssSupportsRule* rule)
  {
    // Prepend previous comments
    flushCssComments();
    // Never hoist nested comments
    RAII_FLAG(hoistComments, false);
    // Let inspect do its magic
    Cssize::visitCssSupportsRule(rule);
  }
  // EO visitCssSupportsRule

  void Output::visitCssAtRule(CssAtRule* rule)
  {
    // Prepend previous comments
    flushCssComments();
    // Never hoist nested comments
    RAII_FLAG(hoistComments, false);
    // Let inspect do its magic
    Cssize::visitCssAtRule(rule);
  }
  // EO visitCssAtRule

  void Output::visitCssMediaRule(CssMediaRule* rule)
  {
    // Avoid null pointer exception
    if (rule == nullptr) return;
    // Skip empty or invisible rule
    if (rule->isInvisibleCss()) return;
    // Prepend previous comments
    flushCssComments();
    // Never hoist nested comments
    RAII_FLAG(hoistComments, false);
    // Let inspect do its magic
    Cssize::visitCssMediaRule(rule);
  }
  // EO visitCssMediaRule

  void Output::visitMap(Map* m)
  {
    // should be handle in check_expression
    throw Exception::InvalidCssValue({}, *m);
  }
  // EO visitMap

  void Output::visitString(String* s)
  {
    if (!in_custom_property) {
      Inspect::visitString(s);
    }
    else if (output_style() == SASS_STYLE_COMPRESSED) {
      // Like dart-sass (`_writeFoldedValue`), replace every line
      // feed and the whitespace following it with a single space.
      const sass::string& value(s->value());
      sass::string folded;
      folded.reserve(value.size());
      for (size_t i = 0; i < value.size(); i++) {
        if (value[i] != $lf) {
          folded += value[i];
          continue;
        }
        folded += ' ';
        while (i + 1 < value.size() &&
          Character::isWhitespace(static_cast<uint8_t>(value[i + 1]))) i++;
      }
      append_token(folded, s);
    }
    else {
      // Like dart-sass (`_writeReindentedValue`), re-indent multi-line
      // values relative to the current indentation. The indentation
      // removed is at most the column of the property name.
      const sass::string& value(s->value());
      size_t lf = value.find($lf);
      if (lf == sass::string::npos) {
        append_token(value, s);
        return;
      }
      bool content = false;
      for (size_t i = lf + 1; i < value.size(); i++) {
        if (!Character::isWhitespace(static_cast<uint8_t>(value[i]))) { content = true; break; }
      }
      if (!content) {
        // Only whitespace after the first line: trim it (but not
        // escaped whitespace) and keep the fact that it existed.
        size_t end = value.size();
        while (end > 0 && Character::isWhitespace(static_cast<uint8_t>(value[end - 1]))) {
          if (end >= 2 && value[end - 2] == $backslash) break;
          end--;
        }
        append_token(value.substr(0, end) + " ", s);
        return;
      }
      add_open_mapping(s, true);
      indent_comment(value, custom_property_column);
      add_close_mapping(s, true);
    }
  }
  // EO visitString

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

}
