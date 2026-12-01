/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#include "sources.hpp"

#include <cstring>
#include "unicode.hpp"
#include "charcode.hpp"
#include "character.hpp"
#include "source_span.hpp"
#include "file.hpp"

namespace Sass {

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Import some namespaces
  using namespace Charcode;
  using namespace Character;

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Base class constructor
  SourceData::SourceData()
    : RefCounted()
  {}

  // Value move constructor
  SourceWithPath::SourceWithPath(
    sass::string&& imp_path,
    sass::string&& abs_path,
    size_t idx) :
    paths(SASS_MEMORY_NEW(Paths, std::move(imp_path), std::move(abs_path))),
    len_content(0),
    len_srcmaps(0),
    srcidx(idx),
    lfs()
  {}

  // Value copy constructor
  SourceWithPath::SourceWithPath(
    const sass::string& imp_path,
    const sass::string& abs_path,
    size_t idx) :
    SourceWithPath(sass::string(imp_path), sass::string(abs_path), idx)
  {}

  SharedPtr<SourceWithPath::Paths> SourceWithPath::copyPaths(const SourceData& source)
  {
    if (const auto* parent = dynamic_cast<const SourceWithPath*>(&source)) {
      if (parent->paths->imp_path.find('\0') == sass::string::npos &&
        parent->paths->abs_path.find('\0') == sass::string::npos) {
        return parent->paths;
      }
    }
    // Preserve the C-string getters' boundaries for other sources and embedded NULs.
    const char* imp = source.getImpPath();
    const char* abs = source.getAbsPath();
    return SASS_MEMORY_NEW(Paths, imp ? imp : "", abs ? abs : "");
  }

  SourceWithPath::SourceWithPath(const SourceData& source) :
    paths(copyPaths(source)),
    len_content(0),
    len_srcmaps(0),
    srcidx(source.getSrcIdx()),
    lfs()
  {}

  void SourceWithPath::resolveAbsPath(const sass::string& pwd) {
    paths = SASS_MEMORY_NEW(Paths, paths->imp_path,
      File::rel2abs(paths->imp_path, pwd, pwd));
  }

  void SourceWithPath::setMissingPaths(const sass::string& imp, const sass::string& abs)
  {
    if (paths->imp_path.empty() || paths->abs_path.empty()) {
      paths = SASS_MEMORY_NEW(Paths,
        paths->imp_path.empty() ? imp : paths->imp_path,
        paths->abs_path.empty() ? abs : paths->abs_path);
    }
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Returns the number of lines. On first call
  // it will calculate the linefeed lookup table.
  // Standard implementation for raw char API
  size_t SourceWithPath::countLines()
  {
    if (lfs.empty()) {
      size_t len = 0;
      lfs.emplace_back(len);
      const char* data = content();
      // Line breaks are LF, CRLF and a CR not followed by LF, like in
      // dart-sass and the scanner (`StringScanner::consumedChar`). An
      // LF followed by CR is two line breaks (the CR starts a new one).
      while (data[len] != 0) {
        if (data[len] == $lf) {
          lfs.emplace_back(len + 1);
        }
        else if (data[len] == $cr && data[len + 1] != $lf) {
          lfs.emplace_back(len + 1);
        }
        ++len;
      }
      lfs.emplace_back(len);
    }

    return lfs.size() - 1;
  }

  // Returns the requested line. Will take interpolations into
  // account to show more accurate debug messages. Calling this
  // can be rather expensive, so only use it for debugging.
  // Standard implementation for raw char API
  sass::string SourceWithPath::getLine(size_t line)
  {
    countLines();
    // `lfs` holds the start offset of every line plus the
    // end offset, so valid lines are `0 .. lfs.size() - 2`.
    if (line + 1 >= lfs.size()) {
      return sass::string();
    }
    size_t first = lfs[line];
    size_t last = lfs[line + 1];
    const char* beg = content() + first;
    const char* end = content() + last;
    // Strip the trailing line break (LF, CR, CRLF or LFCR).
    // Each line only ends with its own break, and we must
    // never read before `beg` (e.g. for an empty first line).
    while (end > beg && (end[-1] == $lf || end[-1] == $cr)) {
      end -= 1;
    }
    return sass::string(beg, end);
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Value copy/move constructor
  // Copied: imp_path and abs_path
  // Moved: content and srcmaps data
  SourceFile::SourceFile(
    const char* imp_path,
    const char* abs_path,
    char* content,
    char* srcmaps,
    size_t srcidx) :
    SourceWithPath(
      imp_path ? imp_path : "",
      abs_path ? abs_path : "",
      srcidx
    ),
    _content(content),
    _srcmaps(srcmaps)
  {
    if (_content != nullptr) {
      len_content = ::strlen(_content);
    }
    if (_srcmaps != nullptr) {
      len_srcmaps = ::strlen(_srcmaps);
    }
  }

  // Only one that has to clean-up
  SourceFile::~SourceFile() {
    sass_free_memory(_content);
    sass_free_memory(_srcmaps);
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  SourceString::SourceString(const SourceData& source, sass::string&& content) :
    SourceWithPath(source),
    _content(std::move(content))
  {
    len_content = _content.length();
  }

  // Value move constructor without srcmaps
  // ToDo: should we try to parse srcmaps?
  SourceString::SourceString(
    const char* abs_path,
    sass::string&& content) :
    SourceWithPath(
      abs_path ? abs_path : "",
      abs_path ? abs_path : "",
      sass::string::npos
    ),
    _content(std::move(content))
  {
    len_content = _content.length();
  }

  // Value copy constructor without srcmaps
  // ToDo: should we try to parse srcmaps?
  SourceString::SourceString(
    const char* abs_path,
    const sass::string& content) :
    SourceWithPath(
      abs_path ? abs_path : "",
      abs_path ? abs_path : "",
      sass::string::npos
    ),
    _content(content)
  {
    len_content = _content.length();
  }

  // Value move constructor with srcmaps
  SourceString::SourceString(
    const char* imp_path,
    const char* abs_path,
    sass::string&& content,
    sass::string&& srcmaps,
    size_t srcidx) :
    SourceWithPath(
      imp_path ? imp_path : "",
      abs_path ? abs_path : "",
      srcidx
    ),
    _content(std::move(content)),
    _srcmaps(std::move(srcmaps))
  {
    len_content = _content.length();
    len_srcmaps = _srcmaps.length();
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Create a synthetic interpolated source. The `data` is the
  // evaluated interpolation, while `around` is the original source
  // where the actual interpolation was given at `pstate` position.
  SourceItpl::SourceItpl(const SourceSpan& pstate,
    sass::string&& data) :
    SourceString(
      *pstate.getSource(), std::move(data)),
    pstate(pstate)
  {
  }

  // Returns adjusted source span with interpolation in mind.
  // The input `pstate` is relative to the interpolation, will
  // return a source span with absolute position in regard of
  // the original document with the interpolation inserted.
  SourceSpan SourceItpl::adjustSourceSpan(SourceSpan& pstate) const
  {
    pstate.position =
      this->pstate.position
      + pstate.position;
    return pstate;
  }

  // Account additional lines if needed.
  size_t SourceItpl::countLines()
  {
    return pstate.getSource()->countLines()
      // Minus lines to replace
      - pstate.span.line - 1
      // Plus lines from insert
      + SourceString::countLines();
  }

  // Returns source with this interpolation inserted.
  // Call is quite expensive, so only use for reporting
  sass::string SourceItpl::getLine(size_t line)
  {
    SourceData* source(pstate.getSource());
    // Calculate last line of insert
    size_t lastLine = size_t(pstate.position.line) - 1
      + SourceString::countLines();

    // Calculate line difference
    size_t lineDelta = 0
      // Plus lines from insert
      + SourceString::countLines()
      // Minus lines to replace
      - pstate.span.line - 1;

    // Get full line before insert
    if (line < pstate.position.line) {
      return source->getLine(line);
    }
    // Fetch first line of insert
    else if (line == pstate.position.line) {
      // Get the line of around to get before part
      sass::string before(source->getLine(line));
      // Check if pstate offset only spans one line
      // Therefore we need to insert into the line
      // Size of `2` means we have only `start` and `end`
      if (lfs.size() == 2) {
        // We remove some lines, need to doctor
        // those together to one single line
        if (pstate.span.line > 0) {
          sass::string after(source->getLine(
            line + pstate.span.line));
          return Unicode::replace(before,
            pstate.position.column,
            sass::string::npos,
            SourceString::getLine(0))
            + Unicode::substr(after,
              pstate.span.column,
              sass::string::npos);
        }
        else {
          // Replace in the middle
          return Unicode::replace(before,
            pstate.position.column,
            pstate.span.column,
            SourceString::getLine(0));
        }
      }
      else {
        // Otherwise we append to substring
        return Unicode::substr(before,
          0, pstate.position.column)
          + SourceString::getLine(0);
      }
    }
    // Now we must be in the inserting part
    // Only happens if we have a full line
    else if (line < lastLine) {
      // Get full line of insert
      return SourceString::getLine(
        line - pstate.position.line);
    }
    // Fetch last line of insert
    else if (line == lastLine) {
      // Get line to append
      sass::string after(
        source->getLine(
          line - lineDelta));
      // Calculate column to cut appending line
      size_t col = pstate.span.line == 0
        ? size_t(pstate.position.column) + pstate.span.column
        : size_t(pstate.span.column);

      // Append to last line to insert
      return SourceString::getLine(
        line - pstate.position.line) +
        Unicode::substr(after,
          col, sass::string::npos);
    }
    else {
      return source->getLine(
        line - lineDelta);
    }
    return sass::string();
  }
  // EO getLine

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Returns adjusted source span regarding interpolation (nothing to do).
  SourceSpan SourceData::adjustSourceSpan(SourceSpan& pstate) const {
    return pstate;
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

}

