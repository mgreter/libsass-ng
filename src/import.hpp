/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#ifndef SASS_IMPORT_HPP
#define SASS_IMPORT_HPP

#include "file.hpp"

#include "hashing.hpp"

namespace Sass {

  // requested import
  class ImportRequest {
  public:
    // requested import path
    sass::string imp_path;
    // parent context path
    sass::string ctx_path;
    // base derived from context path
    // this really just acts as a cache
    sass::string base_path;
    // Consider `.import` files?
    bool considerImports = false;
  public:
    ImportRequest(
      const sass::string& imp_path,
      const sass::string& ctx_path,
      bool considerImports) :
      imp_path(File::normalize_import_path(imp_path)),
      ctx_path(File::make_canonical_path(ctx_path)),
      base_path(File::dir_name(ctx_path)),
      considerImports(considerImports)
    {
      //if (base_path == "stream://") {
      //  base_path = PWD();
      //}
    }

    bool operator==(const ImportRequest& other) const {
      return std::tie(considerImports, imp_path, ctx_path)
        == std::tie(other.considerImports, other.imp_path, other.ctx_path);
    }

    bool operator<(const ImportRequest& other) const {
      return std::tie(considerImports, imp_path, ctx_path)
        < std::tie(other.considerImports, other.imp_path, other.ctx_path);
    }

    ImportRequest() {};
  };

  // a resolved include (final import)
  class ResolvedImport : public ImportRequest {
  public:
    // resolved absolute path
    sass::string abs_path;
    // which importer to use
    SassImportSyntax syntax;
  public:
    ResolvedImport(
      ImportRequest imp,
      sass::string abs_path,
      SassImportSyntax syntax)
      : ImportRequest(std::move(imp)),
      abs_path(std::move(abs_path)),
      syntax(syntax)
    {}
  };


  // Base class for entry points
  class Import : public RefCounted {
  public:
    SourceDataObj source;
    SassImportSyntax syntax;
    char* error = nullptr;
    void loadIfNeeded(BackTraces& traces, const sass::string& pwd);
    bool isLoaded() const;
    const char* getImpPath() const;
    const char* getAbsPath() const;
    const char* getFileName() const;
    // This is used by custom importer
    // Easiest way to communicate back
    const char* getErrorMsg() const;
    void setErrorMsg(const char* msg);
    Import(SassImportSyntax syntax = SASS_IMPORT_AUTO) :
      syntax(syntax)
    {}

    ~Import() {
      sass_free_c_string(error);
    }

    Import(
      SourceData* source,
      SassImportSyntax syntax);

    CAPI_WRAPPER(Import, SassImport);
  };

}

namespace std {
  template <> struct hash<Sass::ImportRequest> {
  public:
    inline size_t operator()(
      const Sass::ImportRequest& import) const
    {
      // Same seeded 64bit hash as `Sass::hash_string` (32bit MurmurHash3
      // has seed independent collisions, enabling hash flooding)
      size_t hash = import.considerImports;
      Sass::hash_combine(hash, Sass::hash_string(import.base_path));

      Sass::hash_combine(hash, Sass::hash_string(import.imp_path));
      return hash;
    }
  };
}

#endif
