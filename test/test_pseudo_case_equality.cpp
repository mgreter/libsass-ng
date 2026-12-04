#include "content_helpers.h"
#include <sass.h>
#include "../src/ast_selectors.hpp"

#include <cstring>
#include <iostream>
#include <set>
#include <unordered_set>

namespace {
using namespace Sass;

struct PseudoLess {
  bool operator()(const PseudoSelector* a, const PseudoSelector* b) const { return *a < *b; }
};
struct PseudoHash {
  size_t operator()(const PseudoSelector* value) const { return value->hash(); }
};
struct PseudoEqual {
  bool operator()(const PseudoSelector* a, const PseudoSelector* b) const { return *a == *b; }
};

void stylesheet(const char* source, const char* expected)
{
  SassCompiler* compiler = sass_make_compiler();
  SassImport* input = test_content_import(source, "pseudo-case.scss");
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  const char* actual = sass_compiler_get_output_string(compiler);
  bool matched = sass_compiler_get_status(compiler) == 0 && actual && std::strcmp(actual, expected) == 0;
  if (!matched) std::cerr << source << "\nExpected: " << expected << "\nActual: " << (actual ? actual : "<error>") << '\n';
  TEST_REQUIRE(matched, "stylesheet result did not match");
  sass_delete_compiler(compiler);
}

void comparison()
{
  PseudoSelector lower(SourceSpan(), "hover"), upper(SourceSpan(), "HOVER"), other(SourceSpan(), "focus");
  PseudoSelector element(SourceSpan(), "hover", true), vendor(SourceSpan(), "-webkit-hover");
  PseudoSelector vendorUpper(SourceSpan(), "-WEBKIT-HOVER");
  TEST_REQUIRE(lower == upper && upper == lower, "pseudo names compare ASCII-case-insensitively");
  TEST_REQUIRE(lower.hash() == upper.hash(), "equal pseudo names hash equally");
  TEST_REQUIRE(!(lower < upper) && !(upper < lower), "equal pseudo names have equivalent ordering");
  TEST_REQUIRE((lower < other) != (other < lower), "different names remain ordered");
  TEST_REQUIRE((lower < other) == (upper < other) && (other < lower) == (other < upper), "equivalent names order consistently against third names");
  std::set<const PseudoSelector*, PseudoLess> ordered{&lower, &other};
  std::unordered_set<const PseudoSelector*, PseudoHash, PseudoEqual> hashed{&lower, &other};
  TEST_REQUIRE(ordered.find(&upper) != ordered.end() && hashed.find(&upper) != hashed.end(), "case variant is found in ordered and hashed sets");
  TEST_REQUIRE(!(lower == element) && !(lower == vendor), "element and vendor prefix remain distinct");
  TEST_REQUIRE(vendor == vendorUpper && vendor.hash() == vendorUpper.hash(), "vendor prefix folds ASCII case");
  PseudoSelector argLower(SourceSpan(), "lang"), argUpper(SourceSpan(), "LANG");
  argLower.argument("en"); argUpper.argument("EN");
  TEST_REQUIRE(!(argLower == argUpper), "arguments remain case-sensitive");
  TEST_REQUIRE((argLower < argUpper) != (argUpper < argLower), "different arguments remain ordered");
  PseudoSelector emptyArguments(SourceSpan(), "HOVER");
  emptyArguments.hasEmptyArguments(true);
  TEST_REQUIRE(!(lower == emptyArguments), "empty parentheses remain distinct");
  PseudoSelector nested(SourceSpan(), "is"), nestedUpper(SourceSpan(), "IS"), nestedOther(SourceSpan(), "IS");
  CompoundSelectorObj a(new CompoundSelector(SourceSpan(), SimpleSelectors{SimpleSelectorObj(new ClassSelector(SourceSpan(), ".a"))}));
  CompoundSelectorObj capitalA(new CompoundSelector(SourceSpan(), SimpleSelectors{SimpleSelectorObj(new ClassSelector(SourceSpan(), ".A"))}));
  nested.selector(a->wrapInComplex3()->wrapInList());
  nestedUpper.selector(a->wrapInComplex3()->wrapInList());
  nestedOther.selector(capitalA->wrapInComplex3()->wrapInList());
  TEST_REQUIRE(nested == nestedUpper && nested.hash() == nestedUpper.hash(), "equal selector arguments remain equal across name case");
  TEST_REQUIRE(!(nested < nestedUpper) && !(nestedUpper < nested), "equal nested selectors have equivalent ordering");
  TEST_REQUIRE(!(nested == nestedOther), "selector argument class names remain case-sensitive");
  PseudoSelector nonAscii1(SourceSpan(), "\xc3\x84"), nonAscii2(SourceSpan(), "\xc3\xa4");
  TEST_REQUIRE(!(nonAscii1 == nonAscii2), "non-ASCII names are not case-folded");
}

void publicBehavior()
{
  stylesheet("@use 'sass:selector'; .x { a: selector.is-superselector(':hover', ':HOVER'); b: selector.is-superselector(':HOVER', ':hover'); c: selector.is-superselector(':hover', ':focus'); d: selector.is-superselector(':lang(en)', ':LANG(en)'); e: selector.is-superselector(':lang(en)', ':LANG(fr)'); f: selector.unify('::before', '::BEFORE') == null; g: selector.unify('::before', '::after') == null; h: selector.extend(':hover', ':HOVER', '.replacement'); i: selector.replace(':hover', ':HOVER', '.replacement'); j: selector.extend(':hover', ':focus', '.replacement'); }",
    ".x {\n  a: true;\n  b: true;\n  c: false;\n  d: true;\n  e: false;\n  f: false;\n  g: true;\n  h: :hover, .replacement;\n  i: .replacement;\n  j: :hover; }\n");
  stylesheet(":hover {x:y} .test {@extend :HOVER}", ":hover, .test {\n  x: y; }\n");
  stylesheet("@use 'sass:selector'; .x { a: selector.extend(':IS(.a)', ':is(.a)', '.b'); b: selector.extend(':IS(.a)', ':is(.A)', '.b'); c: selector.extend(':-webkit-any(.a)', ':-WEBKIT-ANY(.a)', '.b'); d: selector.extend(':lang(en)', ':LANG(fr)', '.b'); }",
    ".x {\n  a: :IS(.a), .b;\n  b: :IS(.a);\n  c: :-webkit-any(.a), .b;\n  d: :lang(en); }\n");
}
}

int main()
{
  TEST_BEGIN();
  TEST_RUN(comparison());
  TEST_RUN(publicBehavior());
  return TEST_END();
}
