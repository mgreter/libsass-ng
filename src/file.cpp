/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
// Bread and butter functions for file reading and writing.
// Mainly ported for windows and *nix flavors for now.
// Inspired by perl module `File::Spec`
/*****************************************************************************/
#include "file.hpp"

// Some functions are heavily inspired by Perl
// https://perldoc.perl.org/File/Basename.html
// https://perldoc.perl.org/File/Spec.html

#ifdef _WIN32
# ifdef __MINGW32__
#  ifndef off64_t
#   define off64_t _off64_t /* Workaround for http://sourceforge.net/p/mingw/bugs/2024/ */
#  endif
# endif
# include <direct.h>
# define S_ISDIR(mode) (((mode) & S_IFMT) == S_IFDIR)
#else
# include <unistd.h>
#endif

#include <sys/stat.h>
#include <memory>
#include <new>
#include <stdexcept>
#include <vector>
#include "import.hpp"
#include "sources.hpp"
#include "unicode.hpp"
#include "utf8/checked.h"
#include "character.hpp"
#include "exceptions.hpp"
#include "string_utils.hpp"
#include "thread_local.hpp"

namespace Sass {

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  bool File::decode_utf16(const char* contents, size_t size, sass::string& decoded)
  {
    bool big_endian = (
      size >= 2 &&
      static_cast<unsigned char>(contents[0]) == 0xFE &&
      static_cast<unsigned char>(contents[1]) == 0xFF
    );
    bool little_endian = (
      size >= 2 &&
      static_cast<unsigned char>(contents[0]) == 0xFF &&
      static_cast<unsigned char>(contents[1]) == 0xFE
    );
    if (!big_endian && !little_endian) return false;

    decoded.clear();
    try {
      if ((size - 2) % 2 != 0) throw utf8::invalid_utf16(0);

      std::vector<utf8::utfchar16_t> source;
      source.reserve((size - 2) / 2);
      for (size_t i = 2; i < size; i += 2) {
        unsigned char first = static_cast<unsigned char>(contents[i]);
        unsigned char second = static_cast<unsigned char>(contents[i + 1]);
        source.push_back(
          big_endian
            ? static_cast<utf8::utfchar16_t>((first << 8) | second)
            : static_cast<utf8::utfchar16_t>((second << 8) | first)
        );
      }
      utf8::utf16to8(source.begin(), source.end(), std::back_inserter(decoded));
    }
    catch (const utf8::exception&) {
      decoded.assign(1, static_cast<char>(0xFF));
    }
    return true;
  }

  static char* decode_file_utf16(char* contents, size_t size)
  {
    struct AllocatedBuffer {
      void operator()(char* buffer) const { sass_free_memory(buffer); }
    };
    std::unique_ptr<char, AllocatedBuffer> original(contents);
    sass::string decoded;
    if (!File::decode_utf16(contents, size, decoded)) return original.release();

    std::unique_ptr<char, AllocatedBuffer> converted(
      static_cast<char*>(sass_alloc_memory(decoded.size() + 1))
    );
    if (converted == nullptr) throw std::bad_alloc();
    std::copy(decoded.begin(), decoded.end(), converted.get());
    converted.get()[decoded.size()] = '\0';
    return converted.release();
  }

  // return the current directory
  // always with forward slashes
  // always with trailing slash
  // always getting it from system
  extern sass::string get_pwd()
  {
    const size_t wd_len = 4096;
    #ifndef _WIN32
    char wd[wd_len];
    char* pwd = getcwd(wd, wd_len);
    // we should check error for more detailed info (e.g. ENOENT)
    // http://man7.org/linux/man-pages/man2/getcwd.2.html#ERRORS
    // Cwd may return null if we are in a directory that has been deleted
    if (pwd == NULL) throw Exception::OperationError("cwd gone missing");
    sass::string cwd = pwd;
    #else
    wchar_t wd[wd_len];
    wchar_t* pwd = _wgetcwd(wd, wd_len);
    // Cwd may return null if we are in a directory that has been deleted
    if (pwd == NULL) throw Exception::OperationError("cwd gone missing");
    // Windows always returns utf16, convert to utf8
    sass::string cwd = Unicode::utf16to8(pwd);
    // Convert backslashes to forward slashes
    // Use low-level replace since ASCII only
    std::replace(cwd.begin(), cwd.end(), '\\', '/');
    #endif
    if (cwd[cwd.length() - 1] != '/') cwd += '/';
    return cwd;
  }
  // EO extern get_pwd

  // Use heap pointer to avoid some compiler issues
  // Has proven to be the most stable, but the memory
  // will kinda leak (not relevant since long living).
  // One known offender is mingw v8.1.0 x86/i686
  // static THREAD_LOCAL(sass::string*) cwd;

  // Initialize current directory once
  // extern void set_cwd(const sass::string& path)
  // {
  //   if (cwd == nullptr) {
  //     // Create object on the heap
  //     cwd = new sass::string();
  //   }
  //   // Assign to heap object
  //   *cwd = path;
  // }
  // EO extern set_cwd

  // Initialize current directory once
  // extern const sass::string& CWD()
  // {
  //   if (cwd == nullptr) {
  //     cwd = new sass::string(get_pwd());
  //   }
  //   return *cwd;
  // }
  // EO extern CWD

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  namespace File {

    // test if path exists and is a file
    // takes optional cache map to improve performance
    // ToDo: optimize stack memory usage (64kb for the resolved path)
    bool file_exists(const sass::string& path, const sass::string& CWD,
      sass::cachemap::str<sass::string, bool>& cache, SassVfs* vfs)
    {
      if (vfs) {
        bool exists = false;
        const sass::string absolute = rel2abs(path, ".", CWD);
        SassVfsStatus status = sass_vfs_exists(vfs, absolute.c_str(), &exists);
        if (status == SASS_VFS_OUT_OF_MEMORY) throw std::bad_alloc();
        if (status != SASS_VFS_OK) throw std::runtime_error(sass_vfs_get_status_message(status));
        return exists;
      }
      bool cachePathReady = path.find('\\') == sass::string::npos && is_absolute_path(path);
      #ifdef _WIN32
        cachePathReady = cachePathReady && path.size() >= 2 &&
          path[0] == '/' && path[1] == '/';
      #endif
      if (cachePathReady) {
        auto cached = cache.find(path);
        if (cached != cache.end()) return cached->second;
      }
      sass::string abspath(join_paths(CWD, path));
      #ifdef _WIN32
        // windows unicode file-paths are encoded in utf16
        if (!(abspath[0] == '/' && abspath[1] == '/')) {
          abspath = "//?/" + abspath;
        }
      #endif
      auto it = cache.find(abspath);
      if (it != cache.end()) {
        return it->second;
      }
      #ifdef _WIN32
        // Use std::unique_ptr to avoid the bug stack allocations
        // Also serves as a first test-balloon to see compiler support
        std::unique_ptr<wchar_t[]> resolved{ new wchar_t[32768] };
        // sass::wstring resolved; resolved.reserve(32768);
        // wchar_t* ptr = const_cast<wchar_t*>(resolved.c_str());
        sass::wstring wpath(Unicode::utf8to16(abspath));
        std::replace(wpath.begin(), wpath.end(), '/', '\\');
        DWORD rv = GetFullPathNameW(wpath.c_str(), 32767, resolved.get(), NULL);
        if (rv > 32767) throw Exception::OperationError("Path is too long");
        if (rv == 0) throw Exception::OperationError("Path could not be resolved");
        DWORD dwAttrib = GetFileAttributesW(resolved.get()); // was 3%
        return cache[abspath] = (dwAttrib != INVALID_FILE_ATTRIBUTES
          && (!(dwAttrib & FILE_ATTRIBUTE_DIRECTORY)));
      #else
        struct stat st_buf;
        // euidaccess might be faster
        return cache[abspath] = (stat (abspath.c_str(), &st_buf) == 0)
          && (!S_ISDIR (st_buf.st_mode));
      #endif
    }

    // return if given path is absolute
    // works with *nix and windows paths
    bool is_absolute_path(sass::string_view path)
    {
      #ifdef _WIN32
        if (path.length() >= 3 && Character::isAlphabetic(static_cast<uint8_t>(path[0])) && path[1] == ':') return true;
      #endif
      size_t i = 0;
      // check if we have a protocol
      if (i < path.size() && Character::isAlphabetic(static_cast<unsigned char>(path[i]))) {
        // skip over all alphanumeric characters
        while (i < path.size() && Character::isAlphanumeric(static_cast<unsigned char>(path[i]))) ++i;
        i = i < path.size() && path[i] == ':' ? i + 1 : 0;
      }
      return i < path.size() && path[i] == '/';
    }
    // EO is_absolute_path

    // Expand 8.3 short names (see declaration)
    sass::string get_long_path(const sass::string& path)
    {
      #ifdef _WIN32
        try {
          sass::wstring wpath(Unicode::utf8to16(path));
          DWORD size = GetLongPathNameW(wpath.c_str(), NULL, 0);
          if (size == 0) return path;
          std::unique_ptr<wchar_t[]> resolved{ new wchar_t[size] };
          DWORD rv = GetLongPathNameW(wpath.c_str(), resolved.get(), size);
          if (rv == 0 || rv >= size) return path;
          sass::string longpath(Unicode::utf16to8(resolved.get()));
          std::replace(longpath.begin(), longpath.end(), '\\', '/');
          return longpath;
        }
        catch (utf8::invalid_utf8&) {
          return path;
        }
      #else
        return path;
      #endif
    }
    // EO get_long_path

    // helper function to find the last directory separator
    inline static size_t find_last_folder_separator(sass::string_view path, size_t limit = sass::string::npos)
    {
      size_t pos;
      size_t pos_p = path.find_last_of('/', limit);
      #ifdef _WIN32
        size_t pos_w = path.find_last_of('\\', limit);
      #else
        size_t pos_w = sass::string::npos;
      #endif
      if (pos_p != sass::string::npos && pos_w != sass::string::npos) {
        pos = std::max(pos_p, pos_w);
      }
      else if (pos_p != sass::string::npos) {
        pos = pos_p;
      }
      else {
        pos = pos_w;
      }
      return pos;
    }
    // EO find_last_folder_separator

    // return only the directory part of path
    sass::string dir_name(const sass::string& path)
    {
      size_t pos = find_last_folder_separator(path);
      if (pos == sass::string::npos) return "";
      else return path.substr(0, pos+1);
    }
    // EO dir_name

    // return only the filename part of path
    sass::string base_name(const sass::string& path)
    {
      size_t pos = find_last_folder_separator(path);
      if (pos == sass::string::npos) return path;
      else return path.substr(pos+1);
    }
    // EO base_name

    // do a logical clean up of the path
    // no physical check on the file-system
    sass::string make_canonical_path (sass::string path)
    {

      // declarations
      size_t pos;

      #ifdef _WIN32
        //convert backslashes to forward slashes
        replace(path.begin(), path.end(), '\\', '/');
      #endif

      pos = 0; // remove all self references inside the path string (`/./`)
      while((pos = path.find("/./", pos)) != sass::string::npos) path.erase(pos, 2);

      // remove all leading and trailing self references
      while(path.size() >= 2 && path[0] == '.' && path[1] == '/' &&
        path.substr(0, 3) != "../") path.erase(0, 2);
      while((pos = path.length()) > 1 && path[pos - 2] == '/' && path[pos - 1] == '.') path.erase(pos - 2);

      size_t proto = 0;
      // check if we have a protocol (a scheme followed by a colon). Like
      // in `abs2rel`, it needs at least two chars to tell it apart from a
      // windows drive letter (`C:/`). This used to post-increment past the
      // first non-alphanumeric char (and past the first char after the
      // slashes), so e.g. `a//b` was not collapsed and `C://x` was kept.
      if (proto < path.size() && Character::isAlphabetic(static_cast<uint8_t>(path[proto]))) {
        // skip over all alphanumeric characters
        while (proto < path.size() && Character::isAlphanumeric(static_cast<uint8_t>(path[proto]))) ++proto;
        // then skip over the mandatory colon
        if (proto >= 2 && proto < path.size() && path[proto] == ':') ++proto;
        else proto = 0; // not a protocol
      }

      // then skip over start slashes (kept, e.g. `file:///` or `//server`)
      while (proto < path.size() && path[proto] == '/') ++proto;

      pos = proto; // collapse multiple delimiters into a single one
      while((pos = path.find("//", pos)) != sass::string::npos) path.erase(pos, 1);

      return path;

    }
    // EO make_canonical_path

    // Import URLs need lexical dot-segment normalization before file lookup:
    // `foo/bar/../baz` should resolve to `foo/baz` even if `foo/bar` does not
    // exist, because filesystem lookup of the unnormalized spelling would
    // fail before reaching `..`. Keep leading parent segments so join_paths
    // can resolve them against the importing directory. Absolute paths and
    // URI URLs are left untouched because they have different semantics.
    sass::string normalize_import_path(const sass::string& path)
    {
      sass::string canonical(make_canonical_path(path));
      if (canonical.empty() || is_absolute_path(canonical) ||
        canonical.find("://") != sass::string::npos)
      {
        return canonical;
      }

      const bool trailing_slash = canonical.back() == '/';
      sass::vector<sass::string_view> segments;
      size_t start = 0;
      while (start <= canonical.size()) {
        size_t end = canonical.find('/', start);
        if (end == sass::string::npos) end = canonical.size();
        sass::string_view segment(canonical.data() + start, end - start);

        if (!segment.empty() && segment != ".") {
          if (segment == ".." && !segments.empty() && segments.back() != "..") {
            segments.pop_back();
          }
          else {
            segments.emplace_back(std::move(segment));
          }
        }

        if (end == canonical.size()) break;
        start = end + 1;
      }

      sass::string normalized;
      for (sass::string_view segment : segments) {
        if (!normalized.empty()) normalized += '/';
        normalized.append(segment.data(), segment.size());
      }
      if (normalized.empty()) normalized = ".";
      if (trailing_slash && normalized.back() != '/') normalized += '/';
      return normalized;
    }

    // join two path segments cleanly together
    // but only if right side is not absolute yet
    sass::string join_paths(sass::string_view l, sass::string_view r)
    {

      #ifdef _WIN32
        // convert Windows backslashes to URL forward slashes
        sass::string normalizedLeft, normalizedRight;
        if (l.find('\\') != sass::string_view::npos) {
          normalizedLeft.assign(l.data(), l.size());
          replace(normalizedLeft.begin(), normalizedLeft.end(), '\\', '/');
          l = normalizedLeft;
        }
        if (r.find('\\') != sass::string_view::npos) {
          normalizedRight.assign(r.data(), r.size());
          replace(normalizedRight.begin(), normalizedRight.end(), '\\', '/');
          r = normalizedRight;
        }
      #endif

      if (l.empty() || is_absolute_path(r)) {
        return r.empty() ? sass::string() : sass::string(r.data(), r.size());
      }
      if (r.empty()) return sass::string(l.data(), l.size());
      bool addSlash = l.back() != '/';

      // this does a logical cleanup of the right hand path
      // Note that this does collapse x/../y sections into y.
      // This is by design. If /foo on your system is a symlink
      // to /bar/baz, then /foo/../cd is actually /bar/cd,
      // not /cd as a naive ../ removal would give you.
      // will only work on leading double dot dirs on rhs
      // therefore it is safe if lhs is already resolved cwd
      while ((r.length() > 3) && ((r.substr(0, 3) == "../") || (r.substr(0, 3)) == "..\\")) {
        // Nothing left to collapse (e.g. "foo/" + "../../x")
        if (l.empty()) break;
        // Account for the separator without appending to either borrowed input.
        size_t L = l.length() + (addSlash ? 1 : 0);
        size_t pos = find_last_folder_separator(l, L - 2);
        // Last segment of lhs (without its trailing slash)
        size_t start = pos == sass::string::npos ? 0 : std::min(pos + 1, L - 1);
        sass::string_view segment = l.substr(start, L - 1 - start);
        // A parent segment can't be collapsed (e.g. "../" + "../x")
        if (segment == "..") break;
        // A single relative segment (e.g. "foo/" + "../x" is "x"), but
        // not the current folder or a drive root (e.g. "./" or "C:/")
        if (pos == sass::string::npos && segment != "." &&
          !segment.empty() && segment.back() != ':') {
          r.remove_prefix(3);
          l = sass::string_view();
          addSlash = false;
          break;
        }
        bool is_slash = pos + 2 == L && (l[pos+1] == '/' || l[pos+1] == '\\');
        bool is_self = pos + 3 == L && (l[pos+1] == '.');
        if (!is_self && !is_slash) r.remove_prefix(3);
        else if (pos == sass::string::npos) break;
        if (pos != sass::string::npos) {
          l = l.substr(0, pos + 1);
          addSlash = false;
        }
      }

      sass::string result;
      const size_t separator = addSlash ? 1 : 0;
      if (r.size() > result.max_size() - separator ||
        l.size() > result.max_size() - separator - r.size()) {
        throw std::length_error("joined path is too long");
      }
      result.reserve(l.size() + separator + r.size());
      if (!l.empty()) result.append(l.data(), l.size());
      if (addSlash) result += '/';
      result.append(r.data(), r.size());
      return result;
    }
    // EO join_paths

    // Append a slash to mark a directory, unless it already ends with one.
    // `CWD + "/"` doubled the slash for root directories (`/` became `//`,
    // which `make_canonical_path` keeps on purpose, e.g. for `//server`).
    // An empty directory still becomes `/`, like before.
    static sass::string as_directory(const sass::string& dir)
    {
      if (!dir.empty()) {
        char last = dir[dir.size() - 1];
        if (last == '/' || last == '\\') return dir;
      }
      return dir + "/";
    }

    // create an absolute path by resolving relative paths with cwd
    // Note: differs if path has trainling slash or not (output follows suit)
    sass::string rel2abs(const sass::string& path, const sass::string& base, const sass::string& CWD)
    {
      return make_canonical_path(join_paths(join_paths(as_directory(CWD), as_directory(base)), path));
    }
    // EO rel2abs

    // create a path that is relative to the given base directory
    // path and base will first be resolved against cwd to make them absolute
    sass::string abs2rel(const sass::string& path, const sass::string& base, const sass::string& CWD)
    {

      sass::string abs_path = rel2abs(path, CWD, CWD);
      sass::string abs_base = rel2abs(base, CWD, CWD);

      // Urls (a protocol followed by ":/") are returned as they are.
      // We assume that protocols must have at least two chars to be
      // valid, to distinguish them from windows drive letters (`C:/`).
      size_t proto = 0;
      if (proto < path.size() && Character::isAlphabetic(static_cast<unsigned char>(path[proto]))) {
        // skip over all alphanumeric characters
        while (proto < path.size() && Character::isAlphanumeric(static_cast<unsigned char>(path[proto]))) ++proto;
        // then check for the mandatory colon and slash
        if (proto >= 2 && proto + 1 < path.size() &&
          path[proto] == ':' && path[proto + 1] == '/') return path;
      }

      #ifdef _WIN32
        // absolute link must have a drive letter, and we know that we
        // can only create relative links if both are on the same drive
        // (drive letters are case insensitive)
        if (!Character::characterEqualsIgnoreCase(static_cast<uint8_t>(abs_base[0]),
          static_cast<uint8_t>(abs_path[0]))) return abs_path;
      #endif

      sass::string stripped_uri = "";
      sass::string stripped_base = "";

      size_t index = 0;
      size_t minSize = std::min(abs_path.size(), abs_base.size());
      for (size_t i = 0; i < minSize; ++i) {
        // Note: `FS_CASE_SENSITIVITY` is always defined (0 or 1)
        #if FS_CASE_SENSITIVITY
          if (abs_path[i] != abs_base[i]) break;
        #else
          // compare the characters in a case insensitive manner
          // windows FS is only case insensitive in ASCII ranges
          if (!Character::characterEqualsIgnoreCase(static_cast<uint8_t>(abs_path[i]),
            static_cast<uint8_t>(abs_base[i]))) break;
        #endif
        if (abs_path[i] == '/') index = i + 1;
      }
      for (size_t i = index; i < abs_path.size(); ++i) {
        stripped_uri += abs_path[i];
      }
      for (size_t i = index; i < abs_base.size(); ++i) {
        stripped_base += abs_base[i];
      }

      size_t left = 0;
      size_t directories = 0;
      for (size_t right = 0; right < stripped_base.size(); ++right) {
        if (stripped_base[right] == '/') {
          const bool parent = right - left == 2 &&
            stripped_base[left] == '.' && stripped_base[left + 1] == '.';
          if (!parent) {
            ++directories;
          }
          else if (directories > 1) {
            --directories;
          }
          else {
            directories = 0;
          }
          left = right + 1;
        }
      }

      sass::string result = "";
      for (size_t i = 0; i < directories; ++i) {
        result += "../";
      }
      result += stripped_uri;

      return result;
    }
    // EO abs2rel

    // Resolution order for ambiguous imports:
    // (1) filename as given
    // (2) underscore + given
    // (3) underscore + given + extension
    // (4) given + extension
    // (5) given + _index.scss
    // (6) given + _index.sass
    static void find_file_or_partial(
      const sass::string& root,
      const sass::string& dirname,
      const sass::string& basename,
      const sass::string& suffix,
      const sass::string& CWD,
      bool considerImports,
      sass::cachemap::str<sass::string, bool>& cache,
      const std::vector<sass::string>& exts,
      sass::vector<ResolvedImport>& candidates, SassVfs* vfs)
    {
      sass::string relPath;
      sass::string absPath;

      if (considerImports) {
        find_file_or_partial(root, dirname, basename + ".import",
          ".sass", CWD, false, cache, {}, candidates, vfs);
        find_file_or_partial(root, dirname, basename + ".import",
          ".scss", CWD, false, cache, {}, candidates, vfs);
        if (candidates.size()) return;
      }

      if (basename[0] != '_') {
        relPath = join_paths(dirname, "_" + basename + suffix);
        absPath = join_paths(root, relPath);
        if (file_exists(absPath, CWD, cache, vfs)) {
          ImportRequest request(relPath, root, considerImports);
          candidates.emplace_back(std::move(request), std::move(absPath), SASS_IMPORT_AUTO);
        }
      }
      relPath = join_paths(dirname, basename + suffix);
      absPath = join_paths(root, relPath);
      if (file_exists(absPath, CWD, cache, vfs)) {
        ImportRequest request(relPath, root, considerImports);
        candidates.emplace_back(std::move(request), std::move(absPath), SASS_IMPORT_AUTO);
      }

      // Don't look for any other suffixes, we already got one!
      if (!suffix.empty()) return;

      for (const auto& ext : exts) {
        if (ext == ".css" && candidates.size()) return;
        if (basename[0] != '_') {
          relPath = join_paths(dirname, "_" + basename + suffix + ext);
          absPath = join_paths(root, relPath);
          if (file_exists(absPath, CWD, cache, vfs)) {
            ImportRequest request(relPath, root, considerImports);
            candidates.emplace_back(std::move(request), std::move(absPath), SASS_IMPORT_AUTO);
          }
        }
        relPath = join_paths(dirname, basename + suffix + ext);
        absPath = join_paths(root, relPath);
        if (file_exists(absPath, CWD, cache, vfs)) {
          ImportRequest request(relPath, root, considerImports);
          candidates.emplace_back(std::move(request), std::move(absPath), SASS_IMPORT_AUTO);
        }
      }
    }

    // Resolution order for ambiguous imports:
    // (1) filename as given
    // (2) underscore + given
    // (3) underscore + given + extension
    // (4) given + extension
    // (5) given + _index.scss
    // (6) given + _index.sass
    sass::vector<ResolvedImport> resolve_includes(
      const sass::string& root,
      const sass::string& file,
      const sass::string& CWD,
      bool forImport,
      sass::cachemap::str<sass::string, bool>& cache,
      const std::vector<sass::string>& exts, SassVfs* vfs)
    {
      // split the filename
      sass::string base(dir_name(file));
      sass::string name(base_name(file));
      sass::vector<ResolvedImport> includes;
      sass::string suffix;
      for (const auto& ext : exts) {
        if (StringUtils::endsWithIgnoreCase(name, ext)) {
          name.resize(name.size() - ext.size());
          suffix = ext;
          break;
        }
      }

      find_file_or_partial(root, base, name, suffix, CWD, forImport, cache, exts, includes, vfs);
      if (includes.size()) return includes;
      sass::string subdir(join_paths(base, name));
      find_file_or_partial(root, subdir, "index", "", CWD, forImport, cache, exts, includes, vfs);
      if (includes.size()) return includes;

      return includes;
    }
    // EO resolve_includes

    // Private helper function for find_file
    static StringVector _find_file(const sass::string& file, const sass::string& CWD, const StringVector& paths, sass::cachemap::str<sass::string, bool>& cache, SassVfs* vfs)
    {
      StringVector includes;
      for (const sass::string& path : paths) {
        sass::string abs_path(join_paths(path, file));
        if (file_exists(abs_path, CWD, cache, vfs)) includes.emplace_back(abs_path);
      }
      return includes;
    }
    // EO find_files

    // helper function to search one file in all include paths
    // this is normally not used internally by libsass (C-API sugar)
    sass::string find_file(const sass::string& file, const sass::string& CWD, const StringVector& paths, sass::cachemap::str<sass::string, bool>& cache, SassVfs* vfs)
    {
      if (file.empty()) return file;
      auto res = _find_file(file, CWD, paths, cache, vfs);
      return res.empty() ? "" : res.front();
    }

    // helper function to resolve a filename
    sass::string find_include(const sass::string& file, const sass::string& CWD, const StringVector& paths, bool forImport, sass::cachemap::str<sass::string, bool>& cache, SassVfs* vfs)
    {
      // search in every include path for a match
      for (size_t i = 0, S = paths.size(); i < S; ++i)
      {
        sass::vector<ResolvedImport> resolved(resolve_includes(paths[i], file, CWD, forImport, cache, { ".sass", ".scss", ".css" }, vfs));
        if (resolved.size()) return resolved[0].abs_path;
      }
      // nothing found
      return sass::string("");
    }

    // try to load the given filename
    // returned memory must be freed
    char* slurp_file(const sass::string& path, const sass::string& CWD, SassVfs* vfs)
    {
      if (vfs) {
        const sass::string absolute = rel2abs(path, ".", CWD);
        SassVfsView* view = nullptr;
        SassVfsStatus status = sass_vfs_acquire(vfs, absolute.c_str(), &view);
        if (status == SASS_VFS_OUT_OF_MEMORY) throw std::bad_alloc();
        if (status != SASS_VFS_OK) throw std::runtime_error(sass_vfs_get_status_message(status));
        struct ReleaseView { SassVfsView* view; ~ReleaseView() { sass_vfs_release(view); } } release{view};
        const size_t length = sass_vfs_get_view_length(view);
        if (length == static_cast<size_t>(-1)) throw std::bad_alloc();
        char* copy = static_cast<char*>(sass_alloc_memory(length + 1));
        if (!copy) throw std::bad_alloc();
        std::memcpy(copy, sass_vfs_get_view_data(view), length);
        copy[length] = 0;
        return decode_file_utf16(copy, length);
      }
      size_t size;
      #ifdef _WIN32
        char* contents;
        DWORD dwBytes;
        // windows unicode file-paths are encoded in utf16
        sass::string abspath(join_paths(CWD, path)); // (join_paths(CWD, path));
        if (!(abspath[0] == '/' && abspath[1] == '/')) {
          abspath = "//?/" + abspath;
        }
        // Use std::unique_ptr to avoid the bug stack allocations
        // Also serves as a first test-balloon to see compiler support
        std::unique_ptr<wchar_t[]> resolved{ new wchar_t[32768] };
        // sass::wstring resolved; resolved.reserve(32768);
        // wchar_t* ptr = const_cast<wchar_t*>(resolved.c_str());
        sass::wstring wpath(Unicode::utf8to16(abspath));
        std::replace(wpath.begin(), wpath.end(), '/', '\\');
        DWORD rv = GetFullPathNameW(wpath.c_str(), 32767, resolved.get(), NULL);
        if (rv > 32767) throw Exception::OperationError("Path is too long");
        if (rv == 0) throw Exception::OperationError("Path could not be resolved");
        HANDLE hFile = CreateFileW(resolved.get(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        if (hFile == INVALID_HANDLE_VALUE) return 0;
        // Always close the handle, also on early returns and exceptions
        struct HandleCloser { HANDLE handle; ~HandleCloser() { CloseHandle(handle); } } closer{ hFile };
        // ToDo: do some file locking here!?
        // Use 64bit size (`GetFileSize` alone drops the high part, which
        // would silently read a truncated file if it is larger than 4GB)
        LARGE_INTEGER fileSize;
        if (!GetFileSizeEx(hFile, &fileSize)) return 0;
        // A single `ReadFile` call is limited to a 32bit length
        if (fileSize.QuadPart < 0 || fileSize.QuadPart >= MAXDWORD)
          throw Exception::OperationError("File is too large");
        DWORD dwFileLength = DWORD(fileSize.QuadPart);
        size = dwFileLength;
        // allocate an extra byte for the null terminator
        contents = (char*) sass_alloc_memory(size_t(dwFileLength) + 1);
        // Reported as a memory error by the compiler (the handle is closed)
        if (contents == nullptr) throw std::bad_alloc();
        // Must read the whole file (otherwise contents is partially uninitialized)
        if (!ReadFile(hFile, contents, dwFileLength, &dwBytes, NULL) || dwBytes != dwFileLength) {
          sass_free_memory(contents);
          throw Exception::OperationError("Could not read file");
        }
        contents[dwFileLength] = '\0'; // ensure null terminator
      #else
        // Read the file using `<cstdio>` instead of `<fstream>` for better portability.
        // The `<fstream>` header initializes `<locale>` which is buggy in GCC4/5 with static linking.
        // https://www.spinics.net/lists/gcchelp/msg46851.html
        // https://github.com/sass/sassc-ruby/issues/128
        // Relative paths are relative to the compiler's working directory
        // (like on Windows), which may differ from the process directory.
        sass::string abspath(join_paths(CWD, path));
        FILE* fd = std::fopen(abspath.c_str(), "rb");
        if (fd == nullptr) return nullptr;
        // Query the size of the opened file (avoids a race between
        // checking the path and opening it, if the file is replaced)
        struct stat st;
        if (fstat(fileno(fd), &st) == -1 || S_ISDIR(st.st_mode)) {
          std::fclose(fd);
          return nullptr;
        }
        size = st.st_size;
        char* contents = static_cast<char*>(sass_alloc_memory(size + 1));
        // Reported as a memory error by the compiler
        if (contents == nullptr) {
          std::fclose(fd);
          throw std::bad_alloc();
        }
        if (std::fread(static_cast<void*>(contents), 1, size, fd) != size) {
          sass_free_memory(contents);
          std::fclose(fd);
          return nullptr;
        }
        if (std::fclose(fd) != 0) {
          sass_free_memory(contents);
          return nullptr;
        }
        contents[size] = '\0';
      #endif
      return decode_file_utf16(contents, size);
    }
    // EO slurp_file

    // Read and return resolved import
    Import* read_import(const ResolvedImport& import, const sass::string& CWD, SassVfs* vfs)
    {
      // try to read the content of the resolved file entry
      // the memory buffer returned to us must be freed by us!
      if (char* contents = slurp_file(import.abs_path, CWD, vfs)) {
        // Return LoadedImport object
        // ToDo: Add sourcemap parsing
        return SASS_MEMORY_NEW(Import,
          SASS_MEMORY_NEW(SourceFile,
            import.imp_path.c_str(),
            import.abs_path.c_str(),
            contents, nullptr
          ), import.syntax);
      }
      // Nothing was found
      return nullptr;
    }
    // EO read_import

  }
  // EO File namespace

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

}
