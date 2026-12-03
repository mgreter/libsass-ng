#ifndef SASS_EMITTER_HPP
#define SASS_EMITTER_HPP

// sass.hpp must go before all system headers
// to get the __EXTENSIONS__ fix on Solaris.
#include "capi_sass.hpp"

#include "sass/base.h"
#include "sass/values.h"
#include "source_map.hpp"
#include "ast_fwd_decl.hpp"
#include "shim/string_view.hpp"
#include <functional>

namespace Sass {

  class Emitter {

    public:
      // Options are borrowed and must outlive the emitter.
      Emitter(const OutputOptions& outopt);
      Emitter(OutputOptions&&) = delete;
      Emitter(const OutputOptions&&) = delete;
      // The output buffer owns its source map and cannot be copied.
      Emitter(const Emitter&) = delete;
      Emitter& operator=(const Emitter&) = delete;
      Emitter(Emitter&&) = default;
      // Assignment cannot rebind the output options reference.
      Emitter& operator=(Emitter&&) = delete;

    protected:
      OutputBuffer wbuf;
    public:
      void reserve(size_t bytes) {
        wbuf.buffer.reserve(bytes);
        if (wbuf.srcmap) wbuf.srcmap->reserve(bytes / 20);
      }
      const sass::string& buffer(void) const { return wbuf.buffer; }
      const OutputBuffer& output(void) { return wbuf; }
      // proxy methods for source maps
      void add_source_index(size_t idx);
      // void set_filename(const sass::string& str);
      void add_open_mapping(const AstNode* node, bool optional);
      void add_close_mapping(const AstNode* node, bool optional);
      void schedule_mapping(const AstNode* node);
      void move_next_mapping(int start, int end = 0);

    public:
      const OutputOptions& outopt;
      size_t indentation;
      size_t scheduled_space;
      size_t scheduled_linefeed;
      const AstNode* scheduled_mapping;

    public:
      // source column of the custom property name (re-indentation)
      size_t custom_property_column;
      // nested lists need parentheses
      sass::vector<SassSeparator> separators;
      bool parentheses_opened;
      bool force_next_mapping;
      bool scheduled_delimiter;
      // Close the next scope on the same line (e.g. `a { /* c */ }`)
      bool close_on_same_line;
      // output strings different in custom css properties
      bool in_custom_property;
      // nested list must not have parentheses
      bool in_declaration;
      bool in_space_array;
      bool in_comma_array;

    public:
      // return buffer as sass::string
      sass::string get_buffer(bool trim = false);
      // flush scheduled space/linefeed
      SassOutputStyle output_style(void) const;
      // add outstanding linefeed
      void finalize(bool final = true);
      // flush scheduled space/linefeed
      void flush_schedules(void) {
        if (scheduled_space || scheduled_linefeed || scheduled_delimiter)
          flush_schedules_impl();
      }
      // prepend some text or token to the buffer
      void prepend_string(const sass::string& text);
      void prepend_output(const OutputBuffer& out);
      // append some text or token to the buffer
      // Views are consumed during the call; no borrowed text is retained.
      void write_string(sass::string_view text);
      void append_string(sass::string_view text);
      void append_string(const char* text, size_t repeat);
      void append_string(sass::string_view text, size_t repeat);
      void indent_comment(sass::string_view text, size_t column);
      // append a single character to buffer
      void write_char(uint8_t chr);
      void append_char(uint8_t chr);
      // append some text or token to the buffer
      // this adds source-mappings for node start and end
      void append_token(sass::string_view text, const AstNode* node);
      // query last appended character
      char last_char();
      bool endsWithWhitespace() const;

    public: // syntax sugar
      void append_indentation();
      void append_optional_space(void);
      void append_mandatory_space(void);
      void append_special_linefeed(void);
      void append_optional_linefeed(void);
      void append_mandatory_linefeed(void);
      void append_scope_opener(AstNode* node = 0);
      void append_scope_closer(AstNode* node = 0);
      void append_comma_separator(void);
      void append_colon_separator(void);
      void append_delimiter(void);

      bool isRelativeColor(const Color* color) const;

    private:
      bool aliases_buffer(sass::string_view text) const {
        std::less<const char*> less;
        return !text.empty() && !less(text.data(), wbuf.buffer.data()) &&
          less(text.data(), wbuf.buffer.data() + wbuf.buffer.size());
      }
      void flush_schedules_impl(void);

  };

}

#endif
