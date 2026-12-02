#include "../src/emitter.hpp"
#include "../src/modules.hpp"
#include "../src/ast_css.hpp"

#include <cassert>

int main()
{
  Sass::OutputOptions options;
  Sass::Emitter emitter(options);
  assert(&emitter.outopt == &options);
  assert(emitter.indentation == 0);
  assert(emitter.scheduled_space == 0);
  assert(emitter.scheduled_linefeed == 0);
  assert(emitter.scheduled_mapping == nullptr);
  assert(emitter.custom_property_column == 0);
  assert(emitter.separators.empty());
  assert(!emitter.parentheses_opened);
  assert(!emitter.force_next_mapping);
  assert(!emitter.scheduled_delimiter);
  assert(!emitter.close_on_same_line);
  assert(!emitter.in_custom_property);
  assert(emitter.in_declaration);
  assert(!emitter.in_space_array);
  assert(!emitter.in_comma_array);
  emitter.append_string("a");
  emitter.append_optional_space();
  emitter.append_string("b");
  assert(emitter.get_buffer() == "a b");

  Sass::Module original("test", nullptr);
  assert(!original.isBuiltIn && !original.isLoaded && !original.isCompiled);
  assert(!original.transitivelyContainsExtensions);
  original.isBuiltIn = true;
  original.isLoaded = true;
  original.isCompiled = true;
  original.transitivelyContainsExtensions = true;
  Sass::Module copy(&original);
  assert(copy.url == "test");
  assert(copy.isBuiltIn && copy.isLoaded && copy.isCompiled);
  assert(copy.transitivelyContainsExtensions);
  assert(copy.compiled == original.compiled);
}
