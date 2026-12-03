#include "content_helpers.h"
#include <sass.h>
#include "../src/ast_selectors.hpp"

#include <cstdlib>
#include <cstring>
#include <iostream>

namespace {
using namespace Sass;

void require(bool condition, const char* message)
{
  TEST_REQUIRE(condition, message);
}

CompoundSelectorObj compound(const char* first, const char* second = nullptr)
{
  SimpleSelectors simples{SimpleSelectorObj(new ClassSelector(SourceSpan(), first))};
  if (second) simples.push_back(SimpleSelectorObj(new ClassSelector(SourceSpan(), second)));
  return CompoundSelectorObj(new CompoundSelector(SourceSpan(), std::move(simples)));
}

PseudoSelectorObj pseudo(const char* name, ComplexSelectors alternatives, bool element = false)
{
  PseudoSelectorObj result(new PseudoSelector(SourceSpan(), name, element));
  result->selector(new SelectorList(SourceSpan(), std::move(alternatives)));
  return result;
}

void simpleSuperselectors()
{
  ClassSelectorObj a(new ClassSelector(SourceSpan(), ".a"));
  ComplexSelectorObj justA(compound(".a")->wrapInComplex3());
  ComplexSelectorObj justB(compound(".b")->wrapInComplex3());
  ComplexSelectorObj both(compound(".a", ".b")->wrapInComplex3());
  ComplexSelectorObj descendant(new ComplexSelector(SourceSpan(), CplxSelComponentVector{
    compound(".b")->wrapInComponent({}), compound(".a")->wrapInComponent({})}));
  require(a->isSuperselector(pseudo("is", {justA}).ptr()), "simple covers :is(.a)");
  require(!a->isSuperselector(pseudo("is", {justB}).ptr()), "simple does not cover :is(.b)");
  require(a->isSuperselector(pseudo("where", {both}).ptr()), "compound alternative contains the subject");
  require(a->isSuperselector(pseudo("is", {justA, both}).ptr()), "every alternative contains the subject");
  require(!a->isSuperselector(pseudo("is", {justA, justB}).ptr()), "one uncovered alternative is enough");
  require(a->isSuperselector(pseudo("is", {descendant}).ptr()), "the last compound is the subject");
  require(!a->isSuperselector(pseudo("has", {justA}).ptr()), ":has constrains a relative element, not the subject");
  require(!a->isSuperselector(pseudo("is", {justA}, true).ptr()), "pseudo-elements are not selector pseudo-classes");
  require(!a->isSuperselector(pseudo("is", {}).ptr()), "empty selector lists are not evidence of coverage");
  require(pseudo("WHERE", {both})->specificity() == 0, "uppercase where has zero specificity");
  require(pseudo("IS", {both})->specificity() == both->specificity(), "uppercase is takes argument specificity");
  require(pseudo("HAS", {both})->specificity() == both->specificity(), "uppercase has takes argument specificity");
  const unsigned long pseudoSpecificity = PseudoSelector(SourceSpan(), "hover").specificity();
  require(pseudo("nth-child", {justA, both})->specificity() == pseudoSpecificity + both->specificity(), "nth-child adds the maximum argument specificity");
  require(pseudo("NTH-CHILD", {justA, both})->specificity() == pseudoSpecificity + both->specificity(), "uppercase nth-child adds the maximum argument specificity");
  require(pseudo("NTH-LAST-CHILD", {justA, both})->specificity() == pseudoSpecificity + both->specificity(), "uppercase nth-last-child adds the maximum argument specificity");
  require(pseudo("-WEBKIT-NTH-CHILD", {both})->specificity() == pseudoSpecificity + both->specificity(), "vendor uppercase nth-child specificity");
  require(!pseudo("not", {})->hasInvisible(), "empty not is not invisible");
  require(!pseudo("NOT", {})->hasInvisible(), "empty uppercase not is not invisible");
  require(pseudo("IS", {})->hasInvisible(), "empty uppercase is remains invisible");
  require(PseudoSelector(SourceSpan(), "HOST").isHost(), "uppercase host is recognized");
  require(!PseudoSelector(SourceSpan(), "HOST", true).isHost(), "pseudo-element is not host class");
  require(pseudo("HOST-CONTEXT", {both})->isHostContext(), "uppercase host-context is recognized");
  require(!PseudoSelector(SourceSpan(), "HOST-CONTEXT").isHostContext(), "host-context without selector is not recognized");
}

void stylesheet(const char* source, const char* expected)
{
  SassCompiler* compiler = sass_make_compiler();
  SassImport* input = test_content_import(source, "selector-followups.scss");
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  const char* output = sass_compiler_get_output_string(compiler);
  const bool matched = sass_compiler_get_status(compiler) == 0 && output &&
    std::strstr(output, expected);
  if (!matched)
    std::cerr << source << "\n" << (output ? output : "no output") << '\n';
  TEST_REQUIRE(matched, "stylesheet output did not contain the expected text");
  sass_delete_compiler(compiler);
}

void stylesheetExact(const char* source, const char* expected, bool error = false)
{
  SassCompiler* compiler = sass_make_compiler();
  SassImport* input = test_content_import(source, "selector-followups.scss");
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  int status = sass_compiler_get_status(compiler);
  const char* actual = status ? sass_error_get_string(sass_compiler_get_error(compiler)) : sass_compiler_get_output_string(compiler);
  const bool matched = (status != 0) == error && actual &&
    std::strcmp(actual, expected) == 0;
  if (!matched)
    std::cerr << source << "\nExpected: " << expected << "\nActual: " << (actual ? actual : "<null>") << '\n';
  TEST_REQUIRE(matched, "stylesheet result did not match the expected output or error");
  sass_delete_compiler(compiler);
}

void publicSelectors()
{
  stylesheet("@use 'sass:selector'; .x { a: selector.is-superselector('.a', ':is(.b)'); b: selector.is-superselector('.a', ':is(.a.b)'); c: selector.is-superselector('.a', ':where(.a, .a.b)'); d: selector.is-superselector('.a', ':is(.a, .b)'); e: selector.is-superselector('.a', ':has(.a)'); f: selector.is-superselector('.a', ':is(.b .a)'); }", "a: false;\n  b: true;\n  c: true;\n  d: false;\n  e: false;\n  f: true;");
  stylesheet("@use 'sass:selector'; .x { a: selector.is-superselector(':IS(.a)', '.a'); b: selector.is-superselector(':WHERE(.a)', '.a'); c: selector.is-superselector(':HAS(.a)', ':has(.a)'); d: selector.is-superselector(':hover', ':is(:hover.foo)'); }", "a: true;\n  b: true;\n  c: true;\n  d: true;");
  stylesheet(":has(.a) {x:y} .b {@extend .a}", ":has(.a, .b)");
  stylesheet(":HAS(.a) {x:y} .b {@extend .a}", ":HAS(.a, .b)");
  stylesheet(":is(.a) {x:y} .b {@extend .a}", ":is(.a, .b)");
  stylesheet(":IS(.a) {x:y} .b {@extend .a}", ":IS(.a, .b)");
  stylesheet(":where(.a) {x:y} .b {@extend .a}", ":where(.a, .b)");
  stylesheet(":WHERE(.a) {x:y} .b {@extend .a}", ":WHERE(.a, .b)");
  stylesheet(":-webkit-any(.a) {x:y} .b {@extend .a}", ":-webkit-any(.a, .b)");
  stylesheet(":-WEBKIT-ANY(.a) {x:y} .b {@extend .a}", ":-WEBKIT-ANY(.a, .b)");
  stylesheet(":-WEBKIT-ANY(.a) {x:y} :-webkit-any(.b) {@extend .a}", ":-WEBKIT-ANY(.a, .b)");
  stylesheet(":HAS(.a) {x:y} :is(.b) {@extend .a}", ":HAS(.a, :is(.b))");
  stylesheet(":NOT(.a) {x:y} :IS(.b) {@extend .a}", ":NOT(.a):NOT(.b)");
  stylesheet(":IS(.a) {x:y} :is(.b) {@extend .a}", ":IS(.a, .b)");
  stylesheet(".a, :is(.a.b) {x:y} .b {@extend .a}", ".a, .b, :is(.b)");
}

void pseudoCaseSelectors()
{
  stylesheetExact(":nth-child(2n of .a, #id), :NTH-CHILD(2n of .a, #id), :nth-last-child(odd of .a), :NTH-LAST-CHILD(ODD OF .a), :-webkit-nth-child(2n of .a), :-WEBKIT-NTH-CHILD(2n of .a) {x:y} .b {@extend .a}",
    ":nth-child(2n of .a, .b, #id), :NTH-CHILD(2n of .a, .b, #id), :nth-last-child(odd of .a, .b), :NTH-LAST-CHILD(odd of .a, .b), :-webkit-nth-child(2n of .a, .b), :-WEBKIT-NTH-CHILD(2n of .a, .b) {\n  x: y; }\n");
  stylesheetExact(":not(.a), :NOT(.a), ::slotted(.a), ::SLOTTED(.a), :current(.a), :CURRENT(.a) {x:y} .b {@extend .a}",
    ":not(.a):not(.b), :NOT(.a):NOT(.b), ::slotted(.a, .b), ::SLOTTED(.a, .b), :current(.a, .b), :CURRENT(.a, .b) {\n  x: y; }\n");
  stylesheetExact(":matches(.a), :MATCHES(.a), :any(.a), :ANY(.a), :host(.a), :HOST(.a), :host-context(.a), :HOST-CONTEXT(.a) {x:y} .b {@extend .a}",
    ":matches(.a, .b), :MATCHES(.a, .b), :any(.a, .b), :ANY(.a, .b), :host(.a, .b), :HOST(.a, .b), :host-context(.a, .b), :HOST-CONTEXT(.a, .b) {\n  x: y; }\n");
  stylesheetExact(":NTH-CHILD(2N OF .a) {x:y} .b {@extend .a}", ":NTH-CHILD(2n of .a, .b) {\n  x: y; }\n");
  stylesheetExact(":NTH-CHILD(2n) {x:y}", ":NTH-CHILD(2n) {\n  x: y; }\n");
  stylesheetExact(":nth-child(bad) {x:y}", "Expected \"n\".", true);
  stylesheetExact(":NTH-CHILD(bad) {x:y}", "Expected \"n\".", true);
  stylesheetExact(":nth-child(2n of ) {x:y}", "expected selector.", true);
  stylesheetExact(":NTH-CHILD(2n of ) {x:y}", "expected selector.", true);
  stylesheetExact("@use 'sass:selector'; .x { a: selector.is-superselector(':nth-child(2n of .a)', ':NTH-CHILD(2n of .a.b)'); b: selector.is-superselector('::slotted(.a)', '::SLOTTED(.a.b)'); c: selector.is-superselector('::SLOTTED(.a)', '::slotted(.a.b)'); d: selector.is-superselector(':nth-child(2n of .a)', ':NTH-CHILD(3n of .a.b)'); e: selector.is-superselector(':-webkit-nth-child(2n of .a)', ':NTH-CHILD(2n of .a.b)'); f: selector.is-superselector(':nth-child(2n of .a)', ':NTH-CHILD(2n)'); }",
    ".x {\n  a: true;\n  b: true;\n  c: true;\n  d: false;\n  e: false;\n  f: false; }\n");
  stylesheetExact("@use 'sass:selector'; .x { a: selector.is-superselector(':nth-last-child(odd of .a)', ':NTH-LAST-CHILD(odd of .a.b)'); b: selector.is-superselector(':-webkit-nth-child(2n of .a)', ':-WEBKIT-NTH-CHILD(2n of .a.b)'); c: selector.is-superselector('::-webkit-slotted(.a)', '::-WEBKIT-SLOTTED(.a.b)'); d: selector.is-superselector('::slotted(.a)', '::SLOTTED(.b)'); }",
    ".x {\n  a: true;\n  b: true;\n  c: true;\n  d: false; }\n");
  stylesheetExact("@use 'sass:selector'; .x { a: selector.unify(':host', '.b') == null; b: selector.unify(':HOST', '.b') == null; c: selector.unify(':host-context(.a)', '.b') == null; d: selector.unify(':HOST-CONTEXT(.a)', '.b') == null; }",
    ".x {\n  a: true;\n  b: true;\n  c: true;\n  d: true; }\n");
  stylesheetExact("@use 'sass:selector'; .x { a: selector.unify(':root .a', '.b .a'); b: selector.unify(':ROOT .a', '.b .a'); c: selector.unify(':scope .a', '.b .a'); d: selector.unify(':SCOPE .a', '.b .a'); }",
    ".x {\n  a: :root .b .a;\n  b: :ROOT .b .a;\n  c: :scope .b .a;\n  d: :SCOPE .b .a; }\n");
  stylesheetExact("@use 'sass:selector'; .x { a: selector.unify(':host .a', '.b .a'); b: selector.unify(':HOST .a', '.b .a'); c: selector.unify(':host-context(.x) .a', '.b .a'); d: selector.unify(':HOST-CONTEXT(.x) .a', '.b .a'); }",
    ".x {\n  a: :host .b .a;\n  b: :HOST .b .a;\n  c: :host-context(.x) .b .a;\n  d: :HOST-CONTEXT(.x) .b .a; }\n");
}
}

int main()
{
  TEST_BEGIN();
  TEST_RUN(simpleSuperselectors());
  TEST_RUN(publicSelectors());
  TEST_RUN(pseudoCaseSelectors());
  return TEST_END();
}
