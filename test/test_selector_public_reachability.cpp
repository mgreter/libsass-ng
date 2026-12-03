#include "content_helpers.h"
#include <sass.h>
#include "../src/ast_selectors.hpp"
#include "../src/ast_css.hpp"
#include "../src/ast_statements.hpp"
#include "../src/extender.hpp"
#include "../src/exceptions.hpp"

#include <cstdlib>
#include <cstring>
#include <iostream>

namespace {
using namespace Sass;

void require(bool condition, const char* message)
{
  TEST_REQUIRE(condition, message);
}

void stylesheet(const char* source, const char* expected, bool success = true)
{
  SassCompiler* compiler = sass_make_compiler();
  SassImport* input = test_content_import(source, "selector-reachability.scss");
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  const char* actual = success ? sass_compiler_get_output_string(compiler)
                               : sass_error_get_string(sass_compiler_get_error(compiler));
  const bool matched = (sass_compiler_get_status(compiler) == 0) == success &&
    actual && (success ? std::strstr(actual, expected) != nullptr :
      std::strcmp(actual, expected) == 0);
  if (!matched)
    std::cerr << source << '\n' << (actual ? actual : "no result") << '\n';
  TEST_REQUIRE(matched, "selector compiler result did not match expected output");
  sass_delete_compiler(compiler);
}

CompoundSelectorObj compound(const char* name)
{
  return CompoundSelectorObj(new CompoundSelector(SourceSpan(),
    SimpleSelectors{SimpleSelectorObj(new ClassSelector(SourceSpan(), name))}));
}

void leadingCombinators()
{
  const SourceSpan span;
  CompoundSelectorObj a = compound(".a"), b = compound(".b");
  SelectorCombinatorObj child(new SelectorCombinator(span, CHILD));
  SelectorCombinatorObj next(new SelectorCombinator(span, SIBLING));
  const SelectorCombinatorVector variants[] = {{}, {child}, {next}, {child, next}};
  for (const auto& left : variants) {
    for (const auto& right : variants) {
      ComplexSelectorObj prefix(new ComplexSelector(span, left,
        CplxSelComponentVector{a->wrapInComponent({})}));
      ComplexSelectorObj base(new ComplexSelector(span, right,
        CplxSelComponentVector{b->wrapInComponent({})}));
      ComplexSelectors woven = weaveParents(prefix, base);
      require(woven.size() == 1 && woven[0]->size() == 1,
        "weaving one parent and an implicit base preserves the parent");
      require(*woven[0]->first()->selector() == *a,
        "weaving does not alter the parent compound");
      SelectorCombinatorVector expected;
      if (left.empty()) expected = right;
      else if (right.empty()) expected = left;
      else if (left.size() == 1 && right.size() == 1 && *left[0] == *right[0]) expected = left;
      require(woven[0]->leadingCombinators().size() == expected.size(),
        "leading combinator merge cardinality");
      for (size_t i = 0; i < expected.size(); ++i)
        require(*woven[0]->leadingCombinators()[i] == *expected[i],
          "leading combinator merge value");
    }
  }
  ComplexSelectorObj prefix(a->wrapInComplex3());
  ComplexSelectorObj empty(new ComplexSelector(span));
  bool rejected = false;
  try { weaveParents(prefix, empty); }
  catch (const char* error) { rejected = std::strcmp(error, "Need base") == 0; }
  require(rejected, "weaving requires a base component");

  CplxSelComponentObj noCombinator(a->wrapInComponent({}));
  CplxSelComponentObj withCombinator(a->wrapInComponent({child}));
  require(!(*noCombinator < *withCombinator), "component ordering with shorter combinators");
}

void attributeUnification()
{
  const SourceSpan span;
  AttributeSelectorObj host(new AttributeSelector(span,
    QualifiedName{"host", "", false}, "", "", true, 0));
  PseudoSelectorObj hostPseudo(new PseudoSelector(span, "host"));
  PseudoSelectorObj isPseudo(new PseudoSelector(span, "is"));
  isPseudo->selector(compound(".a")->wrapInComplex3()->wrapInList());
  PseudoSelectorObj hover(new PseudoSelector(span, "hover"));
  ClassSelectorObj cls(new ClassSelector(span, ".a"));
  require(host->unify({SimpleSelectorObj(cls.ptr())}).empty(), "host-named attribute rejects ordinary selector");
  require(host->unify({SimpleSelectorObj(hover.ptr())}).empty(), "host-named attribute rejects argument-free pseudo");
  SimpleSelectors unified = host->unify({SimpleSelectorObj(hostPseudo.ptr()), SimpleSelectorObj(isPseudo.ptr())});
  require(unified.size() == 3 && unified[0] == host && unified[1] == hostPseudo && unified[2] == isPseudo,
    "host-named attribute preserves permitted pseudo operands");

  PseudoSelectorObj isComplex(new PseudoSelector(span, "is"));
  isComplex->selector(new SelectorList(span, ComplexSelectors{ComplexSelectorObj(new ComplexSelector(span,
    CplxSelComponentVector{compound(".a")->wrapInComponent({}), compound(".b")->wrapInComponent({})}))}));
  require(!cls->isSuperselector(isComplex.ptr()), "a simple selector cannot cover a complex is argument");
}

void parentResolution()
{
  const SourceSpan span;
  BackTraces traces;
  CompoundSelectorObj explicitParent(new CompoundSelector(span));
  explicitParent->withExplicitParent(true);
  ComplexSelectorObj emptyComplex(new ComplexSelector(span));
  SelectorListObj emptyParent(new SelectorList(span, ComplexSelectors{emptyComplex}));
  ComplexSelectors resolved = explicitParent->resolveParentSelectors2(emptyParent, traces, {}, {}, false);
  require(resolved.size() == 1 && resolved[0]->first()->selector()->withExplicitParent(),
    "an empty parent complex preserves an explicit parent");
  CompoundSelectorObj emptyCompound(new CompoundSelector(span));
  SelectorListObj emptyTail(emptyCompound->wrapInComplex3()->wrapInList());
  resolved = explicitParent->resolveParentSelectors2(emptyTail, traces, {}, {}, false);
  require(resolved.size() == 1 && resolved[0]->first()->selector()->withExplicitParent(),
    "an empty parent compound preserves an explicit parent");
  CompoundSelectorObj suffixed(new CompoundSelector(span,
    SimpleSelectors{SimpleSelectorObj(new ClassSelector(span, ".child"))}));
  suffixed->withExplicitParent(true);
  bool rejected = false;
  try { suffixed->resolveParentSelectors2(emptyTail, traces, {}, {}, false); }
  catch (const Exception::InvalidParent&) { rejected = true; }
  require(rejected, "nonempty child rejects an empty parent compound");
}

void incompatibleModuleMedia()
{
  const SourceSpan span;
  BackTraces traces;
  ExtensionStore receiver(ExtensionStore::NORMAL, traces);
  ExtensionStoreObj screen(new ExtensionStore(ExtensionStore::NORMAL, traces));
  ExtensionStoreObj print(new ExtensionStore(ExtensionStore::NORMAL, traces));
  CssMediaQueryVectorObj screenQueries(new CssMediaQueryVector());
  screenQueries->push_back(CssMediaQueryObj(new CssMediaQuery(span, StringVector{"screen"})));
  CssMediaQueryVectorObj printQueries(new CssMediaQueryVector());
  printQueries->push_back(CssMediaQueryObj(new CssMediaQuery(span, StringVector{"print"})));
  SelectorListObj extender(compound(".extender")->wrapInComplex3()->wrapInList());
  SimpleSelectorObj target(new ClassSelector(span, ".target"));
  ExtendRuleObj rule(new ExtendRule(SourceSpan(), nullptr));
  screen->addExtension(extender, target, screenQueries, rule);
  print->addExtension(extender, target, printQueries, rule);
  sass::vector<ExtensionStoreObj> modules{screen, print};
  bool rejected = false;
  try { receiver.addExtensions(modules); }
  catch (const Exception::RuntimeException& error) {
    rejected = std::strstr(error.what(), "You may not @extend the same selector from within different media queries.") != nullptr;
  }
  require(rejected, "module extensions cannot merge different media contexts");
}

void simultaneousExtensionLimit()
{
  const SourceSpan span;
  BackTraces traces;
  ExtensionStore receiver(ExtensionStore::NORMAL, traces);
  ExtensionStoreObj module(new ExtensionStore(ExtensionStore::NORMAL, traces));
  ExtendRuleObj rule(new ExtendRule(SourceSpan(), nullptr));
  CplxSelComponentVector components;
  for (size_t i = 0; i < 10; ++i) {
    const auto targetName = ".target" + std::to_string(i);
    const auto extenderName = ".extender" + std::to_string(i);
    CompoundSelectorObj target = compound(targetName.c_str());
    components.push_back(target->wrapInComponent({}));
    SelectorListObj extender(compound(extenderName.c_str())->wrapInComplex3()->wrapInList());
    module->addExtension(extender, target->first(), nullptr, rule);
  }
  SelectorListObj selector(new SelectorList(span,
    ComplexSelectors{ComplexSelectorObj(new ComplexSelector(span, std::move(components)))}));
  BoxObj original(receiver.addSelector(selector, nullptr));
  sass::vector<ExtensionStoreObj> modules{module};
  bool rejected = false;
  try { receiver.addExtensions(modules); }
  catch (const Exception::EndlessExtendError&) { rejected = true; }
  require(rejected, "simultaneous independent extensions enforce the result-size limit");
  require(original->_inner->value == selector, "failed extension preserves the published selector");
}
}

int main()
{
  TEST_BEGIN();
  TEST_RUN(leadingCombinators());
  TEST_RUN(attributeUnification());
  TEST_RUN(parentResolution());
  TEST_RUN(incompatibleModuleMedia());
  TEST_RUN(simultaneousExtensionLimit());
  TEST_CASE("selector superselector and unification edge cases", [&] {
    stylesheet("@use 'sass:selector'; .x { a: selector.is-superselector('.a', ':is(.a .b)'); }", "a: false;");
    stylesheet("@use 'sass:selector'; .x { a: selector.is-superselector(':not(.a)', '#b'); }", "a: false;");
    stylesheet("@use 'sass:selector'; .x { a: selector.is-superselector('.a > + .b', '.a > .b'); }", "a: false;");
    stylesheet("@use 'sass:selector'; .x { a: inspect(selector.unify('#a > div .x', '#a > span .x')); }",
      "a: #a > div #a > span .x, #a > span #a > div .x;");
    stylesheet("@use 'sass:selector'; .x { a: selector.unify('#a ~ .x', '#b + .x'); }", "a: #a ~ #b + .x;");
    stylesheet("@use 'sass:selector'; .x { a: selector.unify('#b + .x', '#a ~ .x'); }", "a: #a ~ #b + .x;");
  });
  TEST_CASE("selector extension preserves pseudo arguments and media boundaries", [&] {
    stylesheet("@use 'sass:selector'; .x { a: selector.extend('.a', '.a.b', '.c'); }", "a: .a;");
    stylesheet("@use 'sass:selector'; .x { a: selector.replace('.a', '.a.b', '.c'); }", "a: .a;");
    // Check original-argument preservation without freezing whether the extension is folded into this pseudo.
    stylesheet("@use 'sass:selector'; .x { a: selector.extend(':HAS(.a)', '.a', ':is(.b)'); }", "a: :HAS(.a");
    stylesheet("@use 'sass:selector'; .x { a: selector.append('.a', '> .b'); }", "Can't append > .b to .a.", false);
    stylesheet("@media screen { .a {x: y} .b {@extend .a} } @media print { .a {x: z} .b {@extend .a} }",
      "You may not @extend selectors across media queries.", false);
  });
  return TEST_END();
}
