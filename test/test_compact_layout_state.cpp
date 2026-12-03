#include "../src/emitter.hpp"
#include "../src/modules.hpp"
#include "../src/ast_css.hpp"
#include "../src/ast_selectors.hpp"

#include <cassert>

int main()
{
  TEST_BEGIN();
  TEST_CASE("emitter compact-layout defaults and spacing", [] {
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
  });
  TEST_CASE("module copies preserve compact state", [] {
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
  });
  TEST_CASE("complex selector construction preserves compact state", [] {
    const Sass::SourceSpan span = Sass::SourceSpan::internal32("layout-test");
    Sass::ComplexSelector empty(span);
    assert(empty.leadingCombinators().empty());
    assert(!empty.chroots() && !empty.hasPreLineFeed() && !empty.hasLineBreak());
    assert(empty.specificity_ == 0xFFFFFFFF);
    assert(empty.maxSpecificity_ == 0xFFFFFFFF);
    assert(empty.minSpecificity_ == 0xFFFFFFFF);
    assert(empty.specificity() == 0 && empty.maxSpecificity() == 0 && empty.minSpecificity() == 0);

    Sass::SelectorCombinatorVector combinators;
    combinators.emplace_back(SASS_MEMORY_NEW(Sass::SelectorCombinator, span, Sass::CHILD));
    const Sass::CplxSelComponentVector components;
    Sass::ComplexSelector fromCopy(span, combinators, components, true);
    assert(fromCopy.chroots() && fromCopy.hasPreLineFeed() && fromCopy.hasLineBreak());
    assert(fromCopy.leadingCombinators().size() == 1);
    assert(fromCopy.leadingCombinators()[0]->isChild());

    Sass::ComplexSelector fromMove(span, Sass::SelectorCombinatorVector(combinators),
      Sass::CplxSelComponentVector(), true);
    assert(!fromMove.chroots() && fromMove.hasPreLineFeed() && fromMove.hasLineBreak());
    assert(fromMove.leadingCombinators().size() == 1);
    assert(fromMove.leadingCombinators()[0]->isChild());

    Sass::ComplexSelector selectorCopy(&fromCopy);
    assert(selectorCopy.chroots() && selectorCopy.hasPreLineFeed() && selectorCopy.hasLineBreak());
    assert(selectorCopy.leadingCombinators().size() == 1);
    assert(selectorCopy.leadingCombinators()[0]->isChild());
    assert(selectorCopy.specificity_ == 0xFFFFFFFF);
    assert(selectorCopy.maxSpecificity_ == 0xFFFFFFFF);
    assert(selectorCopy.minSpecificity_ == 0xFFFFFFFF);
  });
  return TEST_END();
}
