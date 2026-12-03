/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#ifndef SASS_FILE_HPP
#define SASS_FILE_HPP

// sass.hpp must go before all system headers
// to get the __EXTENSIONS__ fix on Solaris.
#include "capi_sass.hpp"

#include <string>
#include <vector>

#include "ast_fwd_decl.hpp"
#include "ast_def_macros.hpp"
#include "memory_config.hpp"
#include "backtrace.hpp"
#include "hashing.hpp"
#include "containers.hpp"
#include "source.hpp"
#include "shim/string_view.hpp"
#include <sass/vfs.h>

namespace Sass {

  // return the current directory
  // always with forward slashes
  extern sass::string get_pwd();

  // return the current directory
  // always with forward slashes
  // extern void set_cwd(const sass::string& path);

  // Should be thread_local?
  // extern const sass::string& CWD();

  namespace File {

    // test if path exists and is a file
    bool file_exists(const sass::string& file, const sass::string& CWD,
      sass::cachemap::str<sass::string, bool>& cache, SassVfs* vfs = nullptr);

    // return if given path is absolute
    // works with *nix and windows paths
    bool is_absolute_path(sass::string_view path);
    // Expand 8.3 short names of an existing absolute path on Windows
    // (e.g. `C:/PROGRA~1/x` to `C:/Program Files/x`), so the same file
    // gets the same path. Returns the path unchanged on failure or POSIX.
    sass::string get_long_path(const sass::string& path);

    // return only the directory part of path
    sass::string dir_name(const sass::string& path);

    // return only the filename part of path
    sass::string base_name(const sass::string&);

    // do a logical clean up of the path
    // no physical check on the file-system
    sass::string make_canonical_path (sass::string path);

    // Normalize dot segments in a relative import URL.
    sass::string normalize_import_path(const sass::string& path);

    // join two path segments cleanly together
    // but only if right side is not absolute yet
    sass::string join_paths(sass::string_view root, sass::string_view name);

    // create an absolute path by resolving relative paths with cwd
    sass::string rel2abs(const sass::string& path, const sass::string& base, const sass::string& CWD);

    // create a path that is relative to the given base directory
    // path and base will first be resolved against cwd to make them absolute
    sass::string abs2rel(const sass::string& path, const sass::string& base, const sass::string& CWD);

    // helper function to resolve a filename
    // searching without variations in all paths
    // sass::string find_file(const sass::string& file, const sass::string& CWD, struct SassCompilerCpp* options);
    sass::string find_file(const sass::string& file, const sass::string& CWD, const StringVector& paths, sass::cachemap::str<sass::string, bool>& cache, SassVfs* vfs = nullptr);

    // helper function to resolve a include filename
    // this has the original resolve logic for sass include
    sass::string find_include(const sass::string& file, const sass::string& CWD, const StringVector& paths, bool forImport, sass::cachemap::str<sass::string, bool>& cache, SassVfs* vfs = nullptr);

    // split a path string delimited by semicolons or colons (OS dependent)
    // StringVector split_path_list(sass::string paths);

    // Decode UTF-16 BOM input; return false when no UTF-16 BOM is present.
    bool decode_utf16(const char* contents, size_t size, sass::string& decoded);

    // try to load the given filename
    // returned memory must be freed
    char* slurp_file(const sass::string& path, const sass::string& CWD, SassVfs* vfs = nullptr);

    // Read and return resolved import
    Import* read_import(const ResolvedImport& import, const sass::string& CWD, SassVfs* vfs = nullptr);

    sass::vector<ResolvedImport> resolve_includes(const sass::string& root, const sass::string& file, const sass::string& CWD, bool forImport,
      sass::cachemap::str<sass::string, bool>& cache, const std::vector<sass::string>& exts = { ".sass", ".scss", ".css" }, SassVfs* vfs = nullptr);

  }

}

#endif
