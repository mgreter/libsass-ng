/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#include "capi_import.hpp"
#include "capi_guard.hpp"

#include "import.hpp"
#include "sources.hpp"
#include "file.hpp"

#include <memory>

extern "C" {

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  using namespace Sass;

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Create import entry by reading from `stdin`.
  struct SassImport* ADDCALL sass_make_stdin_import(const char* path)
  {
    return capiGuard<struct SassImport*>(__func__, nullptr, [&]() {
      std::istreambuf_iterator<char> begin(std::cin), end;
      sass::string text(begin, end); // consume everything
      sass::string decoded;
      if (File::decode_utf16(text.data(), text.size(), decoded)) {
        text = std::move(decoded);
      }
      Import* import = SASS_MEMORY_NEW(Import,
        SASS_MEMORY_NEW(SourceString,
          path ? path : "stream://stdin",
          std::move(text)),
        SASS_IMPORT_AUTO);
      import->refcount += 1;
      return import->wrap(); });
  }
  // EO sass_make_stdin_import

  // Create import entry to load the passed input path.
  struct SassImport* ADDCALL sass_make_file_import(const char* imp_path)
  {
    return capiGuard<struct SassImport*>(__func__, nullptr, [&]() {
      Import* loaded = SASS_MEMORY_NEW(Import,
        SASS_MEMORY_NEW(SourceFile,
          imp_path, imp_path,
          nullptr, nullptr),
        SASS_IMPORT_AUTO);
      loaded->refcount += 1;
      return loaded->wrap(); });
  }
  // EO sass_make_file_import

  // Create import entry for the passed data with optional path.
  // Note: the `content` is copied; the caller keeps ownership of the
  // passed memory (string literals and borrowed buffers are fine).
  struct SassImport* ADDCALL sass_make_content_import(const char* content, const char* path)
  {
    return capiGuard<struct SassImport*>(__func__, nullptr, [&]() {
      Import* loaded = SASS_MEMORY_NEW(Import,
        SASS_MEMORY_NEW(SourceString,
          path ? path : "stream://stdin",
          path ? path : "stream://stdin",
          content ? content : "",
          ""),
        SASS_IMPORT_AUTO);
      loaded->refcount += 1;
      return loaded->wrap(); });
  }
  // EO sass_make_content_import

  // Create single import entry returned by the custom importer inside the list.
  // Note: source/srcmap can be empty to let LibSass do the file resolving.
  // Note: we take ownership of the passed `source` and `srcmap` memory.
  struct SassImport* ADDCALL sass_make_import(const char* imp_path, const char* abs_path,
    char* source, char* srcmap, enum SassImportSyntax format)
  {
    std::unique_ptr<char, decltype(&sass_free_memory)> owned_source(source, sass_free_memory);
    std::unique_ptr<char, decltype(&sass_free_memory)> owned_srcmap(srcmap, sass_free_memory);
    return capiGuard<struct SassImport*>(__func__, nullptr, [&]() {
      SourceDataObj data = new SourceFile(imp_path, abs_path, source, srcmap);
      owned_source.release();
      owned_srcmap.release();
      #ifdef DEBUG_SHARED_PTR
      data->trace(__FILE__, __LINE__);
      #endif
      std::unique_ptr<Import> import(new Import(data.ptr(), format));
      #ifdef DEBUG_SHARED_PTR
      import->trace(__FILE__, __LINE__);
      #endif
      // Use reference counter
      import->refcount += 1;
      return Import::wrap(import.release()); });
  }
  // EO sass_make_import

  // Just in case we have some stray import structs
  void ADDCALL sass_delete_import(struct SassImport* import)
  {
    Import& object = Import::unwrap(import);
    if (object.refcount <= 1) {
      object.refcount = 0;
      delete &object;
    }
    else {
      object.refcount -= 1;
    }
  }
  // EO sass_delete_import

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Getter for specific import format for the given import (force css/sass/scss or set to auto)
  enum SassImportSyntax ADDCALL sass_import_get_type(const struct SassImport* entry)
  {
    return Import::unwrap(entry).syntax;
  }

  // Setter for specific import format for the given import (force css/sass/scss or set to auto)
  void ADDCALL sass_import_set_syntax(struct SassImport* import, enum SassImportSyntax syntax)
  {
    // Invalid values are ignored
    if (!capiEnumInRange(syntax, SASS_IMPORT_AUTO, SASS_IMPORT_CSS)) return;
    Import::unwrap(import).syntax = syntax;
  }

  // Getter for original import path (as seen when parsed)
  const char* ADDCALL sass_import_get_imp_path(const struct SassImport* entry)
  {
    return Import::unwrap(entry).getImpPath();
  }

  // Getter for resolve absolute path (after being resolved)
  const char* ADDCALL sass_import_get_abs_path(const struct SassImport* entry)
  {
    return Import::unwrap(entry).getAbsPath();
  }

  // Getter for import error message (used by custom importers).
  // If error is not `nullptr`, the import must be considered as failed.
  const char* ADDCALL sass_import_get_error_message(struct SassImport* entry)
  {
    return Import::unwrap(entry).getErrorMsg();
  }

  // Setter for import error message (used by custom importers).
  // If error is not `nullptr`, the import must be considered as failed.
  void ADDCALL sass_import_set_error_message(struct SassImport* entry, const char* msg)
  {
    return Import::unwrap(entry).setErrorMsg(msg);
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Create new list container for imports.
  struct SassImportList* ADDCALL sass_make_import_list(void)
  {
    return capiGuard<struct SassImportList*>(__func__, nullptr,
      [&]() { return new SassImportList; });
  }

  // Release memory of list container and all children.
  void ADDCALL sass_delete_import_list(struct SassImportList* list)
  {
    if (list == nullptr) return;
    for (auto import : *list) {
      sass_delete_import(import);
    }
    delete list;
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Return number of items currently in the list.
  size_t ADDCALL sass_import_list_size(struct SassImportList* list)
  {
    if (list == nullptr) return 0;
    return list->size();
  }

  // Remove and return first item in the list (as in a fifo queue).
  struct SassImport* ADDCALL sass_import_list_shift(struct SassImportList* list)
  {
    if (list == nullptr) return nullptr;
    if (list->empty()) return nullptr;
    auto ptr = list->front();
    list->pop_front();
    return ptr;
  }

  // Append additional import to the list container. The list takes over the
  // reference owned by the caller (do not delete the import afterwards).
  void ADDCALL sass_import_list_push(struct SassImportList* list, struct SassImport* import)
  {
    if (list == nullptr) return;
    if (import == nullptr) return;
    capiGuardVoid(__func__, [&]() {
      // The list takes over the reference, release it if that fails
      try { list->push_back(import); }
      catch (...) { sass_delete_import(import); throw; }
    });
  }

  // Append additional import to the list container and takes ownership of the import.
  // Same as `sass_import_list_push`: the list takes over the reference owned by the
  // caller (released via `sass_delete_import_list` or passed on by `shift`). This
  // previously also decremented the reference count, leaving imports in the list
  // without any counted owner, which caused use-after-free once LibSass used them.
  void ADDCALL sass_import_list_emplace(struct SassImportList* list, struct SassImport* import)
  {
    sass_import_list_push(list, import);
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

}
