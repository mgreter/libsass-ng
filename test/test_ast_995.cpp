#include "content_helpers.h"
#include "../src/ast_css.hpp"
#include "../src/ast_selectors.hpp"
#include "../src/ast_values.hpp"
#include "../src/compiler.hpp"
#include "../src/css_imported.hpp"
#include "../src/eval.hpp"
#include "../src/exceptions.hpp"
#include "../src/inspect.hpp"
#include "../src/modules.hpp"
#include "../src/stylesheet.hpp"
#include <sass.h>

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <vector>

namespace {
using namespace Sass;

Value* returnNull(FN_PROTOTYPE)
{
  return new Null(pstate);
}

void forwardedDiamond()
{
  Compiler compiler;
  EnvRoot& root = compiler.varRoot;
  EnvRefs* shared = root.createInternalScope();
  EnvRef value = shared->createVariable(EnvKey("shared"));
  EnvRefs* left = root.createInternalScope();
  EnvRefs* right = root.createInternalScope();
  Module leftModule("left.scss", left);
  Module rightModule("right.scss", right);
  left->module = &leftModule;
  right->module = &rightModule;
  leftModule.mergedFwdVar[EnvKey("shared")] = value.offset;
  rightModule.mergedFwdVar[EnvKey("shared")] = value.offset;
  EnvRefs consumer(root, nullptr, false, false, false);
  consumer.forwards.push_back(left);
  consumer.forwards.push_back(right);
  EnvRef found = consumer.findVarIdx(EnvKey("shared"));
  assert(found.isValid() && found.offset == value.offset && found.idxs == nullptr);
}

class ForwardFixtures {
public:
  ForwardFixtures() {
    const char* text[] = {"@forward 'ast-995-shared';", "@forward 'ast-995-shared';", "$shared: 42;",
      "@import url('theme.css'); b { color: red; }"};
    for (size_t i = 0; i < 4; ++i) {
      FILE* file = std::fopen(names[i], "wx");
      if (!file) std::abort();
      const int wrote = std::fputs(text[i], file);
      const int closed = std::fclose(file);
      if (wrote < 0 || closed != 0) std::abort();
    }
  }
  ~ForwardFixtures() {
    for (size_t i = 0; i < 4; ++i)
      if (std::remove(names[i]) != 0) std::abort();
  }
private:
  const char* names[4] = {"ast-995-left.scss", "ast-995-right.scss", "ast-995-shared.scss", "ast-995-import.scss"};
};

void compileForwardedDiamond()
{
  ForwardFixtures files;
  SassCompiler* compiler = sass_make_compiler();
  SassImport* entry = test_content_import(
    "@use 'ast-995-left' as *; @use 'ast-995-right' as *; a { value: $shared; }",
    "ast-995-entry.scss");
  assert(compiler && entry);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  sass_compiler_add_include_paths(compiler, ".");
  sass_compiler_set_entry_point(compiler, entry);
  sass_delete_import(entry);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  if (sass_compiler_get_status(compiler) != 0)
    std::fprintf(stderr, "%s\n", sass_error_get_string(sass_compiler_get_error(compiler)));
  assert(sass_compiler_get_status(compiler) == 0);
  assert(std::strcmp(sass_compiler_get_output_string(compiler), "a {\n  value: 42;\n}\n") == 0);
  sass_delete_compiler(compiler);

  compiler = sass_make_compiler();
  entry = test_content_import("a { @import 'ast-995-import'; }", "ast-995-entry.scss");
  assert(compiler && entry);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  sass_compiler_add_include_paths(compiler, ".");
  sass_compiler_set_entry_point(compiler, entry);
  sass_delete_import(entry);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  if (sass_compiler_get_status(compiler) != 0)
    std::fprintf(stderr, "%s\n", sass_error_get_string(sass_compiler_get_error(compiler)));
  assert(sass_compiler_get_status(compiler) == 0);
  assert(std::strcmp(sass_compiler_get_output_string(compiler),
    "a {\n  @import url(\"theme.css\");\n}\na b {\n  color: red;\n}\n") == 0);
  sass_delete_compiler(compiler);
}

void nestedPseudoExtension()
{
  SassCompiler* compiler = sass_make_compiler();
  SassImport* entry = test_content_import(
    "%target { color: red } :not(:not(.a)) { @extend %target; } "
    ".x .y { @extend :not(.a) !optional; }", "ast-995-extension.scss");
  assert(compiler && entry);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  sass_compiler_set_entry_point(compiler, entry);
  sass_delete_import(entry);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  if (sass_compiler_get_status(compiler) != 0)
    std::fprintf(stderr, "%s\n", sass_error_get_string(sass_compiler_get_error(compiler)));
  assert(sass_compiler_get_status(compiler) == 0);
  assert(std::strcmp(sass_compiler_get_output_string(compiler),
    ":not(:not(.a)) {\n  color: red;\n}\n") == 0);
  sass_delete_compiler(compiler);
}

void frameNestingLimit()
{
  Compiler compiler;
  const size_t initial = compiler.envstack.size();
  std::vector<std::unique_ptr<EnvFrame>> frames;
  bool rejected = false;
  try {
    while (true) frames.emplace_back(new EnvFrame(compiler, false));
  }
  catch (const Exception::RecursionLimitError& error) {
    rejected = true;
    assert(sass::string(error.what()) == Exception::msg_recursion_limit);
    assert(compiler.envstack.size() == SassMaxNesting + 1);
  }
  assert(rejected);
  while (!frames.empty()) frames.pop_back();
  assert(compiler.envstack.size() == initial);
}

void childInsertion()
{
  const SourceSpan span;
  CssRootObj root(new CssRoot(span));
  CssAtRuleObj first(new CssAtRule(span, root, sass::string("layer"), sass::string("a")));
  root->addChildAt(first, false);
  CssAtRuleObj other(new CssAtRule(span, root, sass::string("layer"), sass::string("b")));
  root->addChildAt(other, false);
  CssAtRuleObj added(new CssAtRule(span, first, sass::string("supports"), sass::string("(x: y)")));
  first->addChildAt(added, true);
  assert(root->size() == 3);
  CssParentNode* copy = root->last()->isaCssParentNode();
  assert(copy && copy != first && copy->equalsIgnoringChildren(first));
  assert(copy->size() == 1 && copy->last() == added && added->parent() == copy);

  CssAtRuleObj another(new CssAtRule(span, first, sass::string("media"), sass::string("screen")));
  first->addChildAt(another, true);
  assert(root->size() == 3 && root->last() == copy);
  assert(copy->size() == 2 && copy->last() == another && another->parent() == copy);
}

void importedRoot()
{
  const SourceSpan span = SourceSpan::internal32("imported.scss");
  Compiler compiler;
  Eval eval(compiler, compiler);
  StylesheetObj sheet(new Stylesheet(span));
  sheet->compiled = new CssRoot(span);
  eval._stylesheet = sheet;
  CssAtRuleObj nested(new CssAtRule(span, sheet->compiled,
    sass::string("media"), sass::string("screen")));
  sheet->compiled->addChildAt(nested, false);
  eval.current = nested;
  CssImportObj import(new CssImport(span, sass::string("theme.css"), sass::string()));
  CssCommentObj comment(new CssComment(span, sass::string("/* from import */")));
  CssRootObj input(new CssRoot(span, CssNodeVector{CssNodeObj(import.ptr()), CssNodeObj(comment.ptr())}));
  ImportedCssVisitor visitor(eval);
  input->accept(&visitor);
  assert(nested->size() == 2);
  assert(nested->elements()[0] == import && nested->elements()[1] == comment);
}

void rootWeaving()
{
  const SourceSpan span;
  CompoundSelectorObj root(new CompoundSelector(span,
    SimpleSelectors{SimpleSelectorObj(new PseudoSelector(span, "root"))}));
  CompoundSelectorObj a(new CompoundSelector(span,
    SimpleSelectors{SimpleSelectorObj(new ClassSelector(span, ".a"))}));
  CompoundSelectorObj b(new CompoundSelector(span,
    SimpleSelectors{SimpleSelectorObj(new ClassSelector(span, ".b"))}));
  SelectorCombinatorObj child(new SelectorCombinator(span, CHILD));
  ComplexSelectorObj prefix(new ComplexSelector(span, CplxSelComponentVector{
    root->wrapInComponent({child}), a->wrapInComponent({})}));
  ComplexSelectorObj base(new ComplexSelector(span, CplxSelComponentVector{
    b->wrapInComponent({child}), a->wrapInComponent({})}));
  ComplexSelectors woven = weaveParents(prefix, base);
  assert(woven.size() == 2);
  for (const auto& selector : woven) {
    assert(selector->inspect().find(":root >") != sass::string::npos);
    assert(selector->inspect().find(".a") != sass::string::npos);
  }
  ComplexSelectors full = weave27(ComplexSelectors{prefix, base}, false);
  assert(full.size() == woven.size());
  for (const auto& selector : full) {
    assert(selector->inspect().find(":root >") != sass::string::npos);
    assert(*selector->last()->selector() == *a);
  }
}

void serialization()
{
  const SourceSpan span = SourceSpan::internal32("ast-995.scss");
  OutputOptions options(SASS_STYLE_EXPANDED, 10);
  Inspect numbers(options);
  numbers.visitNumber(-(std::numeric_limits<double>::quiet_NaN)(), "px");
  assert(numbers.buffer() == "calc(NaN * 1px)");

  Compiler compiler;
  EnvRefs* refs = compiler.varRoot.createInternalScope();
  Module module("dir/a%b.scss", refs);
  ModuleRef reference(span, refs, nullptr, &module);
  Inspect out(options);
  reference.accept(&out);
  assert(out.buffer() == "get-module()");

  OutputOptions cssOptions(SASS_STYLE_TO_CSS, 10);
  Inspect css(cssOptions);
  bool rejected = false;
  try { reference.accept(&css); }
  catch (const Exception::InvalidCssValue& error) {
    rejected = true;
    assert(sass::string(error.what()) == "get-module() isn't a valid CSS value.");
  }
  assert(rejected);

  uint32_t mixinIndex = compiler.createBuiltInMixin(EnvKey("test-mixin"), "", returnNull);
  CallableObj callable = compiler.varRoot.getMixin(EnvRef(compiler.varRoot.idxs, mixinIndex));
  assert(callable);
  Mixin mixin(span, callable);
  Inspect mixinOut(options);
  mixin.accept(&mixinOut);
  assert(mixinOut.buffer() == "get-mixin(\"test-mixin\")");
  rejected = false;
  try { mixin.accept(&css); }
  catch (const Exception::InvalidCssValue& error) {
    rejected = true;
    assert(sass::string(error.what()) == "get-mixin(\"test-mixin\") isn't a valid CSS value.");
  }
  assert(rejected);

  OutputOptions mappedOptions(SASS_STYLE_EXPANDED, 10);
  mappedOptions.mapopt.mode = SASS_SRCMAP_CREATE;
  Emitter mapped(mappedOptions);
  Number node(span, 7);
  mapped.add_source_index(0);
  mapped.append_string("7");
  mapped.schedule_mapping(&node);
  mapped.add_close_mapping(&node, false);
  assert(mapped.scheduled_mapping == nullptr);
  assert(mapped.get_buffer() == "7");
}
}

int main()
{
  TEST_BEGIN();
  TEST_RUN(forwardedDiamond());
  TEST_RUN(compileForwardedDiamond());
  TEST_RUN(nestedPseudoExtension());
  TEST_RUN(frameNestingLimit());
  TEST_RUN(childInsertion());
  TEST_RUN(importedRoot());
  TEST_RUN(rootWeaving());
  TEST_RUN(serialization());
  return TEST_END();
}
