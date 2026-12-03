#include <sass.h>
#include "../src/ast_selectors.hpp"

#include <cstdlib>
#include <cstring>
#include <iostream>

namespace {
using namespace Sass;

void require(bool condition, const char* message)
{
  if (!condition) {
    std::cerr << message << '\n';
    std::abort();
  }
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
}

void stylesheet(const char* source, const char* expected)
{
  SassCompiler* compiler = sass_make_compiler();
  SassImport* input = sass_make_content_import(source, "selector-followups.scss");
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  const char* output = sass_compiler_get_output_string(compiler);
  if (sass_compiler_get_status(compiler) != 0 || !output || !std::strstr(output, expected)) {
    std::cerr << source << "\n" << (output ? output : "no output") << '\n';
    std::abort();
  }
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
}

int main()
{
  simpleSuperselectors();
  publicSelectors();
}
