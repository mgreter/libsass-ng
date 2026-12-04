/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#include "capi_compiler.hpp"
#include "capi_guard.hpp"

#include <iostream>
#include <fstream>
#include <cstring>
#include <memory>
#include "logger.hpp"
#include "compiler.hpp"
#include "exceptions.hpp"

namespace Sass {

  void freeze_vfs_parents(SassVfs* vfs);
  SassVfs* create_virtual_only_vfs(SassVfs* parent, const char* base);

  /////////////////////////////////////////////////////////////////////////
  // Some specific implementations that could also go into C++ part
  // ToDo: maybe we should guard all C-API functions this way!?
  /////////////////////////////////////////////////////////////////////////

  // Promote and format error onto compiler with given status, message and traces
  int handle_error(Compiler& compiler, int status, const char* what, StackTraces* traces)
  {

    sass::ostream error;
    bool has_final_lf = false;
    Logger& logger(compiler);
    error << "Error: ";
    // Add message and ensure it is
    // added with a final line-feed.
    const char* msg = what;
    if (msg != nullptr) {
      error << msg;
      while (*msg) {
        has_final_lf =
          *msg == '\r' ||
          *msg == '\n';
        ++msg;
      }
      if (!has_final_lf) {
        error << STRMLF;
      }
    }

    sass::ostream formatted;
    print_wrapped(error.str(), compiler.columns, formatted);

    // Clear the previous array
    compiler.error.traces.clear();
    // Some stuff is only logged if we have some traces
    // Otherwise we don't know where the error comes from
    if (traces && traces->size() > 0) {
      // Write traces to string with some indentation
      logger.writeStackTraces(formatted, *traces, "  ");
      // Copy items over to error object
      compiler.error.traces = *traces;
    }

    // Attach stuff to error object
    compiler.error.what.clear();
    compiler.error.status = status;
    if (what) compiler.error.what = what;
    compiler.error.formatted = formatted.str();
    compiler.state = SASS_COMPILER_FAILED;

    // Return status again
    return status;
  }
  // EO handle_error

  // Main entry point to catch errors
  static int handle_error(Compiler& compiler)
  {
    // Re-throw last error
    try { throw; }
    // Catch LibSass specific error cases
    catch (Exception::Base & e) { handle_error(compiler, 1, e.what(), &e.traces); }
    // Bad allocations can always happen, maybe we should exit in this case?
    catch (std::bad_alloc & e) { handle_error(compiler, 2, e.what()); }
    // Other errors should not really happen and indicate more severe issues!
    catch (std::exception & e) { handle_error(compiler, 3, e.what()); }
    catch (sass::string & e) { handle_error(compiler, 4, e.c_str()); }
    catch (const char* what) { handle_error(compiler, 4, what); }
    catch (...) { handle_error(compiler, 5, "unknown"); }
    // Return the error state
    return compiler.error.status;
  }
  // EO handle_error

  // allow one error handler to throw another error
  // this can happen with invalid utf8 and json lib
  // ToDo: this might be obsolete but doesn't hurt!?
  static int handle_errors(Compiler& compiler)
  {
    try { return handle_error(compiler); }
    catch (...) { return handle_error(compiler); }
  }
  // EO handle_errors

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Main implementation (caller is wrapped in try/catch)
  static void _sass_compiler_parse(Compiler& compiler)
  {
    compiler.parse();
  }
  // EO _sass_compiler_parse

  // Main implementation (caller is wrapped in try/catch)
  static void _sass_compiler_compile(Compiler& compiler)
  {
    compiler.compile();
  }
  // EO _sass_compiler_compile

  // Main implementation (caller is wrapped in try/catch)
  static void _sass_compiler_render(Compiler& compiler)
  {

    // Bail out if we had any previous errors
    if (compiler.error.status != 0) return;
    // Make sure compile step was called before
    if (compiler.compiled22 == nullptr) return;

    // This will hopefully use move semantics
    OutputBuffer output(compiler.renderCss());
    compiler.content71 = std::move(output.buffer);

    // Create options to render source map and footer.
    SrcMapOptions& options(compiler.mapopt);
    // Deduct some options always from original values.
    // ToDo: is there really any need to customize this?
    if (options.origin.empty() || options.origin == "stream://stdout") {
      options.origin = compiler.getOutputPath();
    }
    if (options.path.empty() || options.path == "stream://stdout") {
      if (!options.origin.empty() && options.origin != "stream://stdout") {
        options.path = options.origin + ".map";
      }
    }

    // Release buffers from a previous render (if any)
    sass_free_c_string(compiler.srcmap);
    sass_free_c_string(compiler.footer);
    compiler.srcmap = nullptr;
    compiler.footer = nullptr;
    switch (options.mode) {
    case SASS_SRCMAP_NONE:
      compiler.srcmap = nullptr;
      compiler.footer = nullptr;
      break;
    case SASS_SRCMAP_CREATE:
      compiler.srcmap = compiler.renderSrcMapJson(*output.srcmap);
      compiler.footer = nullptr; // Don't add link, just create map file
      break;
    case SASS_SRCMAP_EMBED_LINK:
      compiler.srcmap = compiler.renderSrcMapJson(*output.srcmap);
      compiler.footer = compiler.renderSrcMapLink(*output.srcmap);
      break;
    case SASS_SRCMAP_EMBED_JSON:
      compiler.srcmap = compiler.renderSrcMapJson(*output.srcmap);
      compiler.footer = compiler.renderEmbeddedSrcMap(*output.srcmap);
      break;
    }

  }
  // EO _sass_compiler_render

  // Main implementation (caller is wrapped in try/catch)
  static void _sass_compiler_write_output(Compiler& compiler)
  {
    compiler.read_policy_started = true;
    if (compiler.no_filesystem) {
      if (compiler.error.status == 0) throw std::runtime_error("output denied by compiler no-filesystem policy");
      return;
    }

    const char* path = compiler.output_path.c_str();

    // Write regular output if no error occurred
    if (compiler.error.status == 0) {

      // ToDo: can we use the same types?
      const char* footer = compiler.footer;
      const char* content = compiler.content71.empty() ?
        nullptr : compiler.content71.c_str();

      // Always write the output file, even if empty, as
      // otherwise the content of a previous run remains
      if (path && compiler.hasOutputFile()) {
        std::ofstream fh(path, std::ios::out | std::ios::binary);
        if (!fh) throw Exception::IoError(compiler,
          "Error opening output file",
          File::abs2rel(path, compiler.PWD, compiler.PWD));
        // Write stuff to the output file
        if (content) { fh << content; }
        if (footer) { fh << footer; }
        // Close file-handle
        fh.close();
        // Check for error state after closing
        // This should report also write errors
        if (!fh) throw Exception::IoError(compiler,
          "Error writing output file",
          File::abs2rel(path, compiler.PWD, compiler.PWD));
      }
      else {
        // Simply print results to stdout
        if (content) std::cout << content;
        if (footer) std::cout << footer;
      }

    }
    // Otherwise write special error css
    else if (path && compiler.hasOutputFile()) {
      std::ofstream fh(path, std::ios::out | std::ios::binary);
      // Compilation has already failed; leave its diagnostic intact if
      // the error stylesheet cannot be opened.
      if (!fh) return;
      // Write stuff to the output file
      compiler.error.writeCss(fh);
      // Close file-handle
      fh.close();
      // Check for error state after closing
      // This should report also write errors
      if (!fh) throw Exception::IoError(compiler,
        "Error writing output file",
        File::abs2rel(path, compiler.PWD, compiler.PWD));
    }

  }
  // EO _sass_compiler_write_output

  // Main implementation (caller is wrapped in try/catch)
  static void _sass_compiler_write_srcmap(Compiler& compiler)
  {
    compiler.read_policy_started = true;
    // Write to srcmap only if no errors occurred
    if (compiler.error.status != 0) return;
    if (compiler.no_filesystem && compiler.srcmap && compiler.hasSrcMapFile())
      throw std::runtime_error("source-map output denied by compiler no-filesystem policy");

    const char* srcmap = compiler.srcmap;
    const char* path = compiler.mapopt.path.empty() ?
      nullptr : compiler.mapopt.path.c_str();

    // Write source-map if needed
    if (srcmap && path && compiler.hasSrcMapFile()) {
      std::ofstream fh(path, std::ios::out | std::ios::binary);
      if (!fh) throw std::runtime_error("Error opening srcmap file");
      // Write stuff to the srcmap file
      if (srcmap) { fh << srcmap; }
      // Close file-handle
      fh.close();
      if (!fh) throw std::runtime_error("Error writing srcmap file");
    }

  }

  static void _sass_compiler_add_custom_function(Compiler& compiler, struct SassFunction* function)
  {
    compiler.registerCustomFunction(function);
  }
  // EO _sass_compiler_add_custom_function

  /////////////////////////////////////////////////////////////////////////
  // On windows we can improve the error handling by also catching
  // structured exceptions. In order for this to work we need a few
  // additional wrapper functions, which fortunately don't cost much.
  /////////////////////////////////////////////////////////////////////////

  #ifdef _MSC_VER
  // Helper function to filter how to handle exceptions
  static int filter(unsigned int code, struct _EXCEPTION_POINTERS* ep)
  {
    // Handle exceptions we can't handle otherwise
    // Because these are not regular C++ exceptions
    if (code == EXCEPTION_ACCESS_VIOLATION)
    {
      return EXCEPTION_EXECUTE_HANDLER;
    }
    else if (code == EXCEPTION_STACK_OVERFLOW)
    {
      return EXCEPTION_EXECUTE_HANDLER;
    }
    else
    {
      // Do not handle any other exceptions here
      // Should be handled by regular try/catch
      return EXCEPTION_CONTINUE_SEARCH;
    }
  }

  // Convert exception codes to strings
  static const char* seException(unsigned int code)
  {
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION:         return "EXCEPTION_ACCESS_VIOLATION";
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:    return "EXCEPTION_ARRAY_BOUNDS_EXCEEDED";
    case EXCEPTION_BREAKPOINT:               return "EXCEPTION_BREAKPOINT";
    case EXCEPTION_DATATYPE_MISALIGNMENT:    return "EXCEPTION_DATATYPE_MISALIGNMENT";
    case EXCEPTION_FLT_DENORMAL_OPERAND:     return "EXCEPTION_FLT_DENORMAL_OPERAND";
    case EXCEPTION_FLT_DIVIDE_BY_ZERO:       return "EXCEPTION_FLT_DIVIDE_BY_ZERO";
    case EXCEPTION_FLT_INEXACT_RESULT:       return "EXCEPTION_FLT_INEXACT_RESULT";
    case EXCEPTION_FLT_INVALID_OPERATION:    return "EXCEPTION_FLT_INVALID_OPERATION";
    case EXCEPTION_FLT_OVERFLOW:             return "EXCEPTION_FLT_OVERFLOW";
    case EXCEPTION_FLT_STACK_CHECK:          return "EXCEPTION_FLT_STACK_CHECK";
    case EXCEPTION_FLT_UNDERFLOW:            return "EXCEPTION_FLT_UNDERFLOW";
    case EXCEPTION_ILLEGAL_INSTRUCTION:      return "EXCEPTION_ILLEGAL_INSTRUCTION";
    case EXCEPTION_IN_PAGE_ERROR:            return "EXCEPTION_IN_PAGE_ERROR";
    case EXCEPTION_INT_DIVIDE_BY_ZERO:       return "EXCEPTION_INT_DIVIDE_BY_ZERO";
    case EXCEPTION_INT_OVERFLOW:             return "EXCEPTION_INT_OVERFLOW";
    case EXCEPTION_INVALID_DISPOSITION:      return "EXCEPTION_INVALID_DISPOSITION";
    case EXCEPTION_NONCONTINUABLE_EXCEPTION: return "EXCEPTION_NONCONTINUABLE_EXCEPTION";
    case EXCEPTION_PRIV_INSTRUCTION:         return "EXCEPTION_PRIV_INSTRUCTION";
    case EXCEPTION_SINGLE_STEP:              return "EXCEPTION_SINGLE_STEP";
    case EXCEPTION_STACK_OVERFLOW:           return "EXCEPTION_STACK_OVERFLOW";
    default: return "UNKNOWN EXCEPTION";
    }
  }
  #endif

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Wrap Structured Exceptions for MSVC (void on no MSVC compilers)
  template <class T, typename ...ARGS> void sass_wrap_msvc_exception(
    T& compiler, void (*fn)(T& compiler, ARGS...), ARGS... args)
  {
    #ifdef _MSC_VER
    __try {
    #endif
      fn(compiler, args...);
    #ifdef _MSC_VER
    }
    __except (filter(GetExceptionCode(), GetExceptionInformation())) {
      throw std::runtime_error(seException(GetExceptionCode()));
    }
    #endif
  }
  // EO sass_wrap_msvc_exception

  // Wrap C++ exceptions and add to logger if any occur
  template <class T, typename ...ARGS> void sass_wrap_exception(
    T& compiler, void (*fn)(T& compiler, ARGS...), ARGS... args)
  {
    // fn(compiler, args...); return;
    try { sass_wrap_msvc_exception(compiler, fn, args...); }
    catch (...) { handle_errors(compiler); }
    // Make the warnings of this phase available via the C-API
    try { compiler.updateWarnings(); }
    catch (...) { handle_errors(compiler); }
  }
  // EO sass_wrap_exception

}
// EO C++ helpers


/////////////////////////////////////////////////////////////////////////
// The actual C-API Implementations
/////////////////////////////////////////////////////////////////////////

extern "C" {

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  using namespace Sass;

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Create a new LibSass compiler context
  struct SassCompiler* ADDCALL sass_make_compiler(void)
  {
    // Returns NULL if the compiler could not be created
    return capiGuard<struct SassCompiler*>(__func__, nullptr,
      [&]() { return Compiler::wrap(new Compiler()); });
  }

  // Release all memory allocated with the compiler
  void ADDCALL sass_delete_compiler(struct SassCompiler* compiler)
  {
    delete &Compiler::unwrap(compiler);
    #ifdef DEBUG_SHARED_PTR
    RefCounted::dumpMemLeaks();
    #endif
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  enum SassVfsStatus ADDCALL sass_compiler_set_vfs(struct SassCompiler* compiler, struct SassVfs* vfs)
  {
    if (!compiler) return SASS_VFS_INVALID_ARGUMENT;
    try {
      Compiler& c = Compiler::unwrap(compiler);
      if (c.state != SASS_COMPILER_CREATED || c.policy_vfs || c.read_policy_failed) return SASS_VFS_INVALID_ARGUMENT;
      if (vfs && !c.work_directory_explicit) c.PWD = sass_vfs_get_base(vfs);
      if (vfs) freeze_vfs_parents(vfs);
      c.vfs = vfs;
      c.fileExistsCache.clear();
      c.resolveCache[0].clear(); c.resolveCache[1].clear();
      return SASS_VFS_OK;
    } catch (const std::bad_alloc&) { return SASS_VFS_OUT_OF_MEMORY; }
      catch (...) { return SASS_VFS_INTERNAL_ERROR; }
  }

  enum SassVfsStatus ADDCALL sass_compiler_set_read_policy(
    struct SassCompiler* compiler, enum SassReadPolicy policy)
  {
    if (!compiler) return SASS_VFS_INVALID_ARGUMENT;
    if (policy != SASS_READ_VIRTUAL_ONLY) return SASS_VFS_INVALID_ARGUMENT;
    try {
      Compiler& c = Compiler::unwrap(compiler);
      if (c.state != SASS_COMPILER_CREATED || c.read_policy_started || c.policy_vfs || c.read_policy_failed)
        return SASS_VFS_INVALID_ARGUMENT;
      c.read_policy_failed = true;
      SassVfs* proxy = create_virtual_only_vfs(c.vfs, c.PWD.c_str());
      c.policy_vfs = proxy; c.vfs = proxy;
      c.fileExistsCache.clear(); c.resolveCache[0].clear(); c.resolveCache[1].clear();
      c.read_policy_failed = false;
      return SASS_VFS_OK;
    } catch (const std::bad_alloc&) { return SASS_VFS_OUT_OF_MEMORY; }
      catch (...) { return SASS_VFS_INTERNAL_ERROR; }
  }

  enum SassVfsStatus ADDCALL sass_compiler_set_no_filesystem(struct SassCompiler* compiler)
  {
    if (!compiler) return SASS_VFS_INVALID_ARGUMENT;
    Compiler& c = Compiler::unwrap(compiler);
    if (c.state != SASS_COMPILER_CREATED || c.read_policy_started || c.policy_vfs || c.read_policy_failed)
      return SASS_VFS_INVALID_ARGUMENT;
    c.no_filesystem = true;
    return sass_compiler_set_read_policy(compiler, SASS_READ_VIRTUAL_ONLY);
  }

  enum SassVfsStatus ADDCALL sass_compiler_read_file(
    struct SassCompiler* compiler, const char* path, struct SassVfsBuffer* output)
  {
    if (output) { output->bytes = NULL; output->length = 0; output->release = NULL; output->release_cookie = NULL; }
    if (!compiler || !path || !*path || !output) return SASS_VFS_INVALID_ARGUMENT;
    try {
      Compiler& c = Compiler::unwrap(compiler);
      c.read_policy_started = true;
      if (c.read_policy_failed) return SASS_VFS_DENIED;
      std::unique_ptr<SassVfs, void (*)(SassVfs*)> temporary(NULL, sass_vfs_delete);
      SassVfs* vfs = c.vfs;
      if (!vfs) {
        temporary.reset(sass_vfs_create());
        if (!temporary) return SASS_VFS_OUT_OF_MEMORY;
        SassVfsStatus status = sass_vfs_set_byte_limit(temporary.get(), 0);
        if (status != SASS_VFS_OK) return status;
        status = sass_vfs_set_file_limit(temporary.get(), 0);
        if (status != SASS_VFS_OK) return status;
        status = sass_vfs_set_disk_fallback(temporary.get(), true);
        if (status != SASS_VFS_OK) return status;
        vfs = temporary.get();
      }
      const sass::string absolute = File::rel2abs(path, ".", c.PWD);
      SassVfsView* view = NULL;
      SassVfsStatus status = sass_vfs_acquire(vfs, absolute.c_str(), &view);
      if (status != SASS_VFS_OK) return status;
      struct ViewGuard { SassVfsView* v; ~ViewGuard() { sass_vfs_release(v); } } guard{view};
      size_t length = sass_vfs_get_view_length(view);
      char* bytes = static_cast<char*>(sass_alloc_memory(length ? length : 1));
      if (!bytes) return SASS_VFS_OUT_OF_MEMORY;
      if (length) std::memcpy(bytes, sass_vfs_get_view_data(view), length);
      output->bytes = bytes; output->length = length;
      return SASS_VFS_OK;
    } catch (const std::bad_alloc&) { return SASS_VFS_OUT_OF_MEMORY; }
      catch (...) { return SASS_VFS_INTERNAL_ERROR; }
  }

  // Parse the entry point and potentially all imports within.
  void ADDCALL sass_compiler_parse(struct SassCompiler* compiler)
  {
    sass_wrap_exception(Compiler::unwrap(compiler), _sass_compiler_parse);
  }

  // Evaluate the parsed entry point and store resulting ast-tree.
  void ADDCALL sass_compiler_compile(struct SassCompiler* compiler)
  {
    sass_wrap_exception(Compiler::unwrap(compiler), _sass_compiler_compile);
  }

  // Render the evaluated ast-tree to get the final output string.
  void ADDCALL sass_compiler_render(struct SassCompiler* compiler)
  {
    sass_wrap_exception(Compiler::unwrap(compiler), _sass_compiler_render);
  }

  // Write or print the output to the console or the configured output path
  void ADDCALL sass_compiler_write_output(struct SassCompiler* compiler)
  {
    sass_wrap_exception(Compiler::unwrap(compiler), _sass_compiler_write_output);
  }

  // Write source-map to configured path if options are set accordingly
  void ADDCALL sass_compiler_write_srcmap(struct SassCompiler* compiler)
  {
    sass_wrap_exception(Compiler::unwrap(compiler), _sass_compiler_write_srcmap);
  }

  // Execute all compiler steps and write/print results
  int ADDCALL sass_compiler_execute(struct SassCompiler* compiler)
  {

    // Execute all compiler phases
    // Will skip steps if one errors
    sass_compiler_parse(compiler);
    sass_compiler_compile(compiler);
    sass_compiler_render(compiler);

    // First print all warnings and deprecation messages
    if (!Compiler::unwrap(compiler).no_filesystem && !sass_compiler_get_suppress_stderr(compiler)) {
      if (sass_compiler_get_warn_string(compiler)) {
        sass_print_stderr(sass_compiler_get_warn_string(compiler));
      }
    }

    // Write/print the results
    sass_compiler_write_output(compiler);
    sass_compiler_write_srcmap(compiler);

    // Include errors from writing in the reported status and diagnostic.
    int result = sass_compiler_get_status(compiler);

    // Check for errors
    if (result != 0 && !Compiler::unwrap(compiler).no_filesystem) {
      // Print error message if we have an error
      const struct SassError* error = sass_compiler_get_error(compiler);
      if (error) sass_print_stderr(sass_error_get_formatted(error));
    }

    // Return exit status
    return result;
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Add additional include paths where LibSass will look for includes.
  // Note: the passed in `paths` can be path separated (`;` on windows, `:` otherwise).
  void ADDCALL sass_compiler_add_include_paths(struct SassCompiler* compiler, const char* paths)
  {
    if (paths == nullptr) return;
    capiGuardVoid(__func__, [&]() {
      Compiler::unwrap(compiler).addIncludePaths(paths);
    });
  }

  // Load dynamic loadable plugins from `paths`. Plugins are only supported on certain OSs and
  // are still in experimental state. This will look for `*.dll`, `*.so` or `*.dynlib` files.
  // It then tries to load the found libraries and does a few checks to see if the library
  // is actually a LibSass plugin. We then call its init hook if the library is compatible.
  // Note: the passed in `paths` can be path separated (`;` on windows, `:` otherwise).
  void ADDCALL sass_compiler_load_plugins(struct SassCompiler* compiler, const char* paths)
  {
    if (paths == nullptr) return;
    capiGuardVoid(__func__, [&]() {
      Compiler::unwrap(compiler).loadPlugins(paths);
    });
  }

  // Add a custom header importer that will always be executed before any other
  // compilations takes place. Useful to prepend a shared copyright header or to
  // provide global variables or functions. This feature is still in experimental state.
  // Note: With the adaption of Sass Modules this might be completely replaced in the future.
  void ADDCALL sass_compiler_add_custom_header(struct SassCompiler* compiler, struct SassImporter* header)
  {
    capiGuardVoid(__func__, [&]() {
      Compiler::unwrap(compiler).addCustomHeader(header); });
  }

  // Add a custom importer that will be executed when a sass `@import` rule is found.
  // This is useful to e.g. rewrite import locations or to load content from remote.
  // For more please check https://github.com/sass/libsass/blob/master/docs/api-importer.md
  // Note: The importer will not be called for regular css `@import url()` rules.
  void ADDCALL sass_compiler_add_custom_importer(struct SassCompiler* compiler, struct SassImporter* importer)
  {
    capiGuardVoid(__func__, [&]() {
      Compiler::unwrap(compiler).addCustomImporter(importer); });
  }

  // Add a custom function that will be executed when the corresponding function call is
  // requested from any sass code. This is useful to provide custom functions in your code.
  // For more please check https://github.com/sass/libsass/blob/master/docs/api-function.md
  // Note: since we need to parse the function signature this may throw an error!
  void ADDCALL sass_compiler_add_custom_function(struct SassCompiler* compiler, struct SassFunction* function)
  {
    if (function == nullptr) return;
    // The signature, lambda and cookie are copied on registration, so
    // the compiler takes over the function and releases it right away
    std::unique_ptr<SassFunction> owned(function);
    // Wrap to correctly trap errors and to fill the error object if needed
    sass_wrap_exception(Compiler::unwrap(compiler), _sass_compiler_add_custom_function, function);
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Set the syntax used for an AUTO entry point.
  void ADDCALL sass_compiler_set_input_syntax(struct SassCompiler* compiler, enum SassImportSyntax syntax)
  {
    // Invalid values are ignored
    if (!capiEnumInRange(syntax, SASS_IMPORT_AUTO, SASS_IMPORT_CSS)) return;
    Compiler::unwrap(compiler).input_syntax = syntax;
  }

  // Setter for output style (see `enum SassOutputStyle` for possible options).
  void ADDCALL sass_compiler_set_output_style(struct SassCompiler* compiler, enum SassOutputStyle style)
  {
    // Invalid values are ignored (`SASS_STYLE_TO_CSS` is internal only)
    if (!capiEnumInRange(style, SASS_STYLE_NESTED, SASS_STYLE_COMPRESSED)) return;
    Compiler::unwrap(compiler).output_style = style;
  }

  // Try to detect and set logger options for terminal colors, unicode and columns.
  void ADDCALL sass_compiler_autodetect_logger_capabilities(struct SassCompiler* compiler)
  {
    Compiler::unwrap(compiler).autodetectCapabalities();
  }

  // Setter for enabling/disabling logging with ANSI colors.
  void ADDCALL sass_compiler_set_logger_colors(struct SassCompiler* compiler, bool enable)
  {
   Compiler::unwrap(compiler).support_colors = enable;
  }

  // Setter for enabling/disabling logging with unicode text.
  void ADDCALL sass_compiler_set_logger_unicode(struct SassCompiler* compiler, bool enable)
  {
    Compiler::unwrap(compiler).support_unicode = enable;
  }

  // Getter for number precision (how floating point numbers are truncated).
  int ADDCALL sass_compiler_get_precision(struct SassCompiler* compiler)
  {
    return Compiler::unwrap(compiler).precision;
  }

  // Setter for number precision (how floating point numbers are truncated).
  void ADDCALL sass_compiler_set_precision(struct SassCompiler* compiler, int precision)
  {
    Compiler::unwrap(compiler).setPrecision(precision);
  }

  // Getter for compiler entry point (which file or data to parse first).
  struct SassImport* ADDCALL sass_compiler_get_entry_point(struct SassCompiler* compiler)
  {
    // Returns nullptr if no entry point was set yet
    Import* entry = Compiler::unwrap(compiler).entry_point;
    return entry ? entry->wrap() : nullptr;
  }

  // Setter for compiler entry point (which file or data to parse first).
  void ADDCALL sass_compiler_set_entry_point(struct SassCompiler* compiler, struct SassImport* import)
  {
    Compiler::unwrap(compiler).entry_point = &Import::unwrap(import);
  }

  // Getter for compiler output path (where to store the result)
  // Note: LibSass does not write the file, implementers should write to this path.
  const char* ADDCALL sass_compiler_get_output_path(struct SassCompiler* compiler)
  {
    return Compiler::unwrap(compiler).output_path.c_str();
  }

  // Setter for compiler output path (where to store the result)
  // Note: LibSass does not write the file, implementers should write to this path.
  void ADDCALL sass_compiler_set_output_path(struct SassCompiler* compiler, const char* output_path)
  {
    capiGuardVoid(__func__, [&]() {
      Compiler::unwrap(compiler).output_path = output_path ? output_path : "stream://stdout"; });
  }

  // Getter for option to suppress anything being printed on stderr (quiet mode)
  bool ADDCALL sass_compiler_get_suppress_stderr(struct SassCompiler* compiler)
  {
    return Compiler::unwrap(compiler).suppress_stderr;
  }

  // Setter for option to suppress anything being printed on stderr (quiet mode)
  void ADDCALL sass_compiler_set_suppress_stderr(struct SassCompiler* compiler, bool suppress)
  {
    Compiler::unwrap(compiler).suppress_stderr = suppress;
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Getter for warnings that occurred during any step.
  const char* ADDCALL sass_compiler_get_warn_string(struct SassCompiler* compiler)
  {
    // Pure getter; `warnings` is updated after every compiler phase
    const Compiler& cpl(Compiler::unwrap(compiler));
    if (cpl.warnings.empty()) return nullptr;
    return cpl.warnings.c_str();
  }

  // Getter for output after parsing, compilation and rendering.
  const char* ADDCALL sass_compiler_get_output_string(struct SassCompiler* compiler)
  {
    if (Compiler::unwrap(compiler).content71.empty()) return nullptr;
    return Compiler::unwrap(compiler).content71.c_str();
  }

  // Getter for footer string containing optional source-map (embedded or link).
  const char* ADDCALL sass_compiler_get_footer_string(struct SassCompiler* compiler)
  {
    return Compiler::unwrap(compiler).footer;
  }

  // Getter for string containing the optional source-mapping.
  const char* ADDCALL sass_compiler_get_srcmap_string(struct SassCompiler* compiler)
  {
    return Compiler::unwrap(compiler).srcmap;
  }

  // Check if implementor is expected to write a output file
  bool ADDCALL sass_compiler_has_output_file(struct SassCompiler* compiler)
  {
    return Compiler::unwrap(compiler).hasOutputFile();
  }

  // Check if implementor is expected to write a source-map file
  bool ADDCALL sass_compiler_has_srcmap_file(struct SassCompiler* compiler)
  {
    return Compiler::unwrap(compiler).hasSrcMapFile();
  }


  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Setter for source-map mode (how to embed or not embed the source-map).
  void ADDCALL sass_compiler_set_srcmap_mode(struct SassCompiler* compiler, enum SassSrcMapMode mode)
  {
    // Invalid values are ignored
    if (!capiEnumInRange(mode, SASS_SRCMAP_NONE, SASS_SRCMAP_EMBED_JSON)) return;
    Compiler::unwrap(compiler).mapopt.mode = mode;
  }

  // Setter for source-map path (where to store the source-mapping).
  // Note: if path is not explicitly given, we will deduct one from output path.
  // Note: LibSass does not write the file, implementers should write to this path.
  void ADDCALL sass_compiler_set_srcmap_path(struct SassCompiler* compiler, const char* path)
  {
    capiGuardVoid(__func__, [&]() {
      Compiler::unwrap(compiler).mapopt.path = path ? path : ""; });
  }

  // Getter for source-map path (where to store the source-mapping).
  // Note: if path is not explicitly given, we will deduct one from output path.
  // Note: the value will only be deducted after the main render phase is completed.
  // Note: LibSass does not write the file, implementers should write to this path.
  const char* ADDCALL sass_compiler_get_srcmap_path(struct SassCompiler* compiler)
  {
    const sass::string& path(Compiler::unwrap(compiler).mapopt.path);
    return path.empty() ? nullptr : path.c_str();
  }

  // Setter for source-map root (simply passed to the resulting srcmap info).
  // Note: if not given, no root attribute will be added to the srcmap info object.
  void ADDCALL sass_compiler_set_srcmap_root(struct SassCompiler* compiler, const char* root)
  {
    capiGuardVoid(__func__, [&]() {
      Compiler::unwrap(compiler).mapopt.root = root ? root : ""; });
  }

  // Setter for source-map file-url option (renders urls in srcmap as `file://` urls)
  void ADDCALL sass_compiler_set_srcmap_file_urls(struct SassCompiler* compiler, bool enable)
  {
    Compiler::unwrap(compiler).mapopt.file_urls = enable;
  }

  // Setter for source-map embed-contents option (includes full sources in the srcmap info)
  void ADDCALL sass_compiler_set_srcmap_embed_contents(struct SassCompiler* compiler, bool enable)
  {
    Compiler::unwrap(compiler).mapopt.embed_contents = enable;
  }

  // Setter to enable more detailed source map (also meaning bigger payload).
  // Mostly useful if you want to post process the results again where the more detailed
  // source-maps might by used by downstream post-processor to point back to original files.
  void ADDCALL sass_compiler_set_srcmap_details(struct SassCompiler* compiler, bool openers, bool closers)
  {
    Compiler::unwrap(compiler).mapopt.enable_closers = closers;
    Compiler::unwrap(compiler).mapopt.enable_openers = openers;
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Getter to return the number of all included files.
  size_t ADDCALL sass_compiler_get_included_files_count(struct SassCompiler* compiler)
  {
    return Compiler::unwrap(compiler).included_sources.size();
  }

  // Getter to return path to the included file at position `n`.
  const char* ADDCALL sass_compiler_get_included_file_path(struct SassCompiler* compiler, size_t n)
  {
    // Returns nullptr if index is out of range
    const auto& sources = Compiler::unwrap(compiler).included_sources;
    if (n >= sources.size()) return nullptr;
    return sources[n]->getAbsPath();
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Getter for current import context. Use `SassImport` functions to query the state.
  const struct SassImport* ADDCALL sass_compiler_get_last_import(struct SassCompiler* compiler)
  {
    // Returns nullptr if called outside of a compilation phase
    const auto& stack = Compiler::unwrap(compiler).import_stack;
    if (stack.empty()) return nullptr;
    return stack.back()->wrap();
  }

  // Returns status code for compiler (0 meaning success, anything else is an error)
  int ADDCALL sass_compiler_get_status(struct SassCompiler* compiler)
  {
    return Compiler::unwrap(compiler).error.status;
  }

  // Returns pointer to error object associated with compiler.
  // Will be valid until the associated compiler is destroyed.
  const struct SassError* ADDCALL sass_compiler_get_error(struct SassCompiler* compiler)
  {
    return &Compiler::unwrap(compiler).error;
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Resolve a file relative to last import or include paths in the sass option struct.
  char* ADDCALL sass_compiler_find_include(const char* file, struct SassCompiler* compiler)
  {
    if (file == nullptr) return nullptr;
    return capiGuard<char*>(__func__, nullptr, [&]() -> char* {
      sass::string path(Compiler::unwrap(compiler).findInclude(file));
      return path.empty() ? nullptr : sass_copy_c_string(path.c_str());
    });
  }

  char* ADDCALL sass_compiler_find_file(const char* file, struct SassCompiler* compiler)
  {
    if (file == nullptr) return nullptr;
    return capiGuard<char*>(__func__, nullptr, [&]() -> char* {
      sass::string path(Compiler::unwrap(compiler).findFile(file));
      return path.empty() ? nullptr : sass_copy_c_string(path.c_str());
    });
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////



  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  //size_t ADDCALL sass_compiler_count_traces(struct SassCompiler* compiler)
  //{
  //  Logger& logger(Compiler::unwrap(compiler));
  //  return logger.callStack.size();
  //}
  //
  //const struct SassTrace* ADDCALL sass_compiler_get_trace(struct SassCompiler* compiler, size_t i)
  //{
  //  Logger& logger(Compiler::unwrap(compiler));
  //  return logger.callStack.at(i).wrap();
  //}
  //
  //const struct SassTrace* ADDCALL sass_compiler_last_trace(struct SassCompiler* compiler)
  //{
  //  Logger& logger(Compiler::unwrap(compiler));
  //  return logger.callStack.back().wrap();
  //}

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  //   bool ADDCALL sass_compiler_get_source_comments(struct SassCompiler* compiler)
  //   {
  //     return Compiler::unwrap(compiler).source_comments;
  //   }
  //
  //   void ADDCALL sass_compiler_set_source_comments(struct SassCompiler* compiler, bool source_comments)
  //   {
  //     Compiler::unwrap(compiler).source_comments = source_comments;
  //   }

  void ADDCALL sass_compiler_set_work_directory(struct SassCompiler* compiler, const char* cwd)
  {
    if (cwd == nullptr) return;
    capiGuardVoid(__func__, [&]() {
      auto& c = Compiler::unwrap(compiler);
      c.PWD = File::rel2abs(sass::string(cwd) + "/", c.PWD, c.PWD);
      c.work_directory_explicit = true;
    });
  }

}
