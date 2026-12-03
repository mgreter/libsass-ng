#include "../src/ast_colors.hpp"
#include "../src/ast_css.hpp"
#include "../src/ast_expressions.hpp"
#include "../src/ast_supports.hpp"
#include "../src/compiler.hpp"
#include "../src/css_every.hpp"
#include "../src/exceptions.hpp"
#include "../src/extension.hpp"
#include "../src/inspect.hpp"
#include "../src/replace_expressions.hpp"
#include "../src/sel_any.hpp"
#include <sass.h>

#include <cassert>
#include <clocale>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <type_traits>

namespace {
using namespace Sass;

static_assert(std::is_constructible<Emitter, OutputOptions&>::value, "Emitter accepts lvalue options");
static_assert(std::is_constructible<Inspect, const OutputOptions&>::value, "Inspect accepts const lvalue options");
static_assert(!std::is_constructible<Emitter, OutputOptions&&>::value, "Emitter must not borrow temporary options");
static_assert(!std::is_constructible<Emitter, const OutputOptions&&>::value, "Emitter must not borrow const temporary options");
static_assert(!std::is_constructible<Inspect, OutputOptions&&>::value, "Inspect must not borrow temporary options");
static_assert(!std::is_constructible<Inspect, const OutputOptions&&>::value, "Inspect must not borrow const temporary options");
static_assert(!std::is_constructible<Inspect, Logger&&>::value, "Inspect must not borrow temporary derived options");

void replaceExpressions()
{
  const SourceSpan span;
  ReplaceExpressionVisitor visitor;
  ExpressionObj number(new NumberExpression(span, new Number(span, 7)));
  InterpolationObj name(new Interpolation(span, new ItplString(span, sass::string("custom"))));
  ExpressionVector args;
  args.push_back(number);
  CallableArgumentsObj arguments(new CallableArguments(span, std::move(args), nullptr, nullptr, nullptr));
  ItplFnExpressionObj function(new ItplFnExpression(span, name, arguments, ""));
  ExpressionObj copy(function->accept(&visitor));
  ItplFnExpression* cloned = dynamic_cast<ItplFnExpression*>(copy.ptr());
  assert(cloned && cloned != function.ptr());
  assert(cloned->itpl() != name && cloned->itpl()->toString() == "custom");
  assert(cloned->arguments() != arguments && cloned->arguments()->positional()[0] == number);

  SupportsConditionObj declaration(new SupportsDeclaration(span, number, number));
  SupportsExpressionObj supports(new SupportsExpression(span, declaration));
  ExpressionObj supportsCopy(supports->accept(&visitor));
  assert(supportsCopy->isaSupportsExpression() && supportsCopy != supports);
  assert(supportsCopy->isaSupportsExpression()->condition() != declaration);
  assert(supportsCopy->isaSupportsExpression()->condition()->isaSupportsDeclaration()->value() == number);

  ExpressionObj color(new ColorExpression(span, Color::rgb(span, 1, 2, 3, 1)));
  ExpressionObj value(new ValueExpression(span, ValueObj(new Number(span, 8))));
  ExpressionObj selector(new SelectorExpression(SourceSpan(span)));
  ExpressionObj conditional(new IfExpression(span, arguments));
  ExpressionObj cssConditional(new CssIfExpression(span));
  ExpressionObj list(new ListExpression(SourceSpan(span)));
  ExpressionObj map(new MapExpression(SourceSpan(span)));
  assert(color->accept(&visitor) == color.ptr());
  assert(value->accept(&visitor) == value.ptr());
  assert(selector->accept(&visitor) == selector.ptr());
  assert(conditional->accept(&visitor) == conditional.ptr());
  assert(cssConditional->accept(&visitor) == cssConditional.ptr());
  assert(list->accept(&visitor) == list.ptr());
  assert(map->accept(&visitor) == map.ptr());
}

void inspectValues()
{
  const SourceSpan span;
  const OutputOptions options(SASS_STYLE_EXPANDED, 10);
  Inspect numbers(options);
  numbers.visitNumber((std::numeric_limits<double>::quiet_NaN)(), "px");
  numbers.append_string(" ");
  numbers.visitNumber(1.5, "em");
  assert(numbers.buffer() == "calc(NaN * 1px) 1.5em");
  Inspect quoted(options);
  quoted.renderQuotedString("it's", '\'');
  assert(quoted.buffer() == "'it\\'s'");
  Number exponentLikeUnit(span, 1, "e-");
  Inspect unitOutput(options);
  exponentLikeUnit.accept(&unitOutput);
  assert(unitOutput.buffer() == "1e-");

  const SassOperator ops[] = {ADD, SUB, MUL, DIV};
  const char* expected[] = {"1 + 2", "1 - 2", "1 * 2", "1 / 2"};
  for (size_t i = 0; i < 4; ++i) {
    ValueObj op(new CalcOperation(span, ops[i], new Number(span, 1), new Number(span, 2)));
    Inspect out(options);
    op->accept(&out);
    assert(out.buffer() == expected[i]);
  }
  Inspect unitsOut(options);
  Units units;
  units.numerators.push_back("px");
  unitsOut._writeCalculationUnits(&units);
  assert(unitsOut.buffer() == "px");

  ColorObj translucent(Color::hwb(span, 180, 0.2, 0.3, 0.5));
  Inspect colorOut(options);
  colorOut.inspect = true;
  translucent->accept(&colorOut);
  assert(colorOut.buffer().find("hwba(") == 0);

  CssCommentObj normal(new CssComment(span, sass::string("/* ordinary */")));
  CssCommentObj important(new CssComment(span, sass::string("/*! retained */"), true));
  Inspect comments(options);
  normal->accept(&comments);
  assert(comments.buffer() == "/* ordinary */");
  comments.indentation = 1;
  important->accept(&comments);
  assert(comments.buffer().find("/*! retained */") != sass::string::npos);
  const OutputOptions compressedOptions(SASS_STYLE_COMPRESSED, 10);
  Inspect compressed(compressedOptions);
  normal->accept(&compressed);
  assert(compressed.buffer().empty());
  important->accept(&compressed);
  assert(compressed.buffer() == "/*! retained */");

  ItplStringObj literal(new ItplString(span, sass::string("literal")));
  Inspect mapOutput(options);
  mapOutput._writeMapElement(literal);
  assert(mapOutput.buffer() == "literal");
  ExpressionObj unevaluated(new VariableExpression(SourceSpan(span), EnvKey("missing")));
  bool threw = false;
  try { mapOutput._writeMapElement(unevaluated); }
  catch (const std::runtime_error& error) {
    threw = true;
    assert(sass::string(error.what()) == "Expression not evaluated");
  }
  assert(threw);
  InterpolationObj expressionText(new Interpolation(span, unevaluated));
  threw = false;
  try { mapOutput.acceptInterpolation(expressionText); }
  catch (const std::runtime_error& error) {
    threw = true;
    assert(sass::string(error.what()) == "Expression not evaluated");
  }
  assert(threw);
  assert(!colorOut._canUseHexForColor(translucent));
}

class FindPlaceholder : public AnySelectorVisitor {
public:
  bool visitPlaceholderSelector(PlaceholderSelector*) override { return true; }
};

class RejectDeclaration : public EveryCssVisitor {
public:
  bool visitCssDeclaration(CssDeclaration*) override { return false; }
};

void visitorDispatch()
{
  const SourceSpan span;
  PlaceholderSelectorObj placeholder(new PlaceholderSelector(span, "%target"));
  CompoundSelectorObj compound(new CompoundSelector(span, SimpleSelectors{SimpleSelectorObj(placeholder.ptr())}));
  SelectorListObj list(compound->wrapInComplex3()->wrapInList());
  PseudoSelectorObj pseudo(new PseudoSelector(span, "is"));
  FindPlaceholder visitor;
  assert(!pseudo->accept(&visitor));
  pseudo->selector(list);
  assert(pseudo->accept(&visitor));
  TypeSelectorObj universal(new TypeSelector(span, "*", ""));
  SimpleSelectors unified = pseudo->unify(SimpleSelectors{SimpleSelectorObj(universal.ptr())});
  assert(unified.size() == 1 && unified[0] == pseudo);
  PseudoSelectorObj host(new PseudoSelector(span, "host"));
  assert(pseudo->unify(SimpleSelectors{SimpleSelectorObj(host.ptr())}).size() == 2);
  SelectorListObj empty(new SelectorList(span));
  const OutputOptions options(SASS_STYLE_EXPANDED, 10);
  Inspect out(options);
  empty->accept(&out);
  assert(out.buffer().empty());
  PseudoSelectorObj where(new PseudoSelector(span, "where"));
  where->selector(list);
  assert(!pseudo->isSuperSelector(where));
  assert(!pseudo->isSuperselectorAF(where));

  CssDeclarationObj declaration(new CssDeclaration(span, "color", new String(span, "red")));
  CssNodeVector children;
  children.emplace_back(declaration.ptr());
  CssRootObj root(new CssRoot(span, std::move(children)));
  RejectDeclaration every;
  assert(!root->accept(&every));
  assert(every.visitCssComment(CssCommentObj(new CssComment(span, sass::string("/* x */")))));
  assert(every.EveryCssVisitor::visitCssDeclaration(declaration));

  CssAtRuleObj at(new CssAtRule(span, nullptr, sass::string("layer"), sass::string("name")));
  CssKeyframeBlockObj frame(new CssKeyframeBlock(span, nullptr, StringVector{"from"}));
  CssSupportsRuleObj supports(new CssSupportsRule(span, nullptr, ValueObj(new String(span, "(display: grid)"))));
  CssMediaQueryVectorObj queries(new CssMediaQueryVector());
  CssMediaRuleObj media(new CssMediaRule(span, nullptr, queries));
  assert(!at->equalsIgnoringChildren(root));
  assert(!frame->equalsIgnoringChildren(root));
  assert(!supports->equalsIgnoringChildren(root));
  assert(!media->equalsIgnoringChildren(root));
}

void compilerWarning()
{
  SassCompiler* compiler = sass_make_compiler();
  SassImport* input = sass_make_content_import("a {x: (5 % 3) / 2}", "input.scss");
  assert(compiler && input);
  sass_import_set_syntax(input, SASS_IMPORT_SCSS);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_logger_colors(compiler, false);
  sass_compiler_set_logger_unicode(compiler, false);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(std::strcmp(sass_compiler_get_output_string(compiler), "a {\n  x: 1;\n}\n") == 0);
  const char* warning = sass_compiler_get_warn_string(compiler);
  assert(warning && std::strstr(warning, "[slash-div]"));
  assert(std::strstr(warning, "Recommendation: math.div(5 % 3, 2) or calc((math.max(5 % 3)) / 2)"));
  sass_delete_compiler(compiler);

  compiler = sass_make_compiler();
  input = sass_make_content_import("@use 'sass:math'; a { x: math.div(5 % 3, 2); y: calc((math.max(5 % 3)) / 2); }", "input.scss");
  assert(compiler && input);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(std::strcmp(sass_compiler_get_output_string(compiler), "a {\n  x: 1;\n  y: 1;\n}\n") == 0);
  sass_delete_compiler(compiler);

  compiler = sass_make_compiler();
  input = sass_make_content_import("@use 'sass:math'; a { x: if(false, math.abs(-1), 2); }", "input.scss");
  assert(compiler && input);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_logger_colors(compiler, false);
  sass_compiler_set_logger_unicode(compiler, false);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(std::strcmp(sass_compiler_get_output_string(compiler), "a {\n  x: 2;\n}\n") == 0);
  warning = sass_compiler_get_warn_string(compiler);
  assert(warning && std::strstr(warning, "Suggestion: if(sass(false): math.abs(-1); else: 2)"));
  sass_delete_compiler(compiler);

  compiler = sass_make_compiler();
  input = sass_make_content_import("@use 'sass:math'; a { x: if(sass(false): math.abs(-1); else: 2); }", "input.scss");
  assert(compiler && input);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(std::strcmp(sass_compiler_get_output_string(compiler), "a {\n  x: 2;\n}\n") == 0);
  sass_delete_compiler(compiler);
}

void selectorWeaving()
{
  const char* source = "@use \"sass:selector\"; a {"
    "a: selector.unify(\"#a ~ .x\", \"#b + .x\");"
    "b: selector.unify(\"#a + .x\", \"#b ~ .x\");"
    "c: selector.unify(\"#a ~ .x\", \"#b ~ .x\");}";
  SassCompiler* compiler = sass_make_compiler();
  SassImport* input = sass_make_content_import(source, "input.scss");
  assert(compiler && input);
  sass_import_set_syntax(input, SASS_IMPORT_SCSS);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  const char* css = sass_compiler_get_output_string(compiler);
  assert(css && std::strcmp(css, "a {\n  a: #a ~ #b + .x;\n  b: #b ~ #a + .x;\n  c: #a ~ #b ~ .x, #b ~ #a ~ .x;\n}\n") == 0);
  assert(sass_compiler_get_warn_string(compiler) == nullptr);
  sass_delete_compiler(compiler);
}

class NumericLocaleGuard {
  std::string original;
public:
  NumericLocaleGuard() : original(std::setlocale(LC_NUMERIC, nullptr)) {}
  ~NumericLocaleGuard() { std::setlocale(LC_NUMERIC, original.c_str()); }
  bool restore() const { return std::setlocale(LC_NUMERIC, original.c_str()) != nullptr; }
};

void localeIndependentCss()
{
  NumericLocaleGuard restoreLocale;
  const char* candidates[] = {
    "German_Germany.1252", "de-DE", "de_DE.UTF-8", "de_DE.utf8", "de_DE"
  };
  const char* selected = nullptr;
  for (const char* locale : candidates) {
    if (!std::setlocale(LC_NUMERIC, locale)) continue;
    const char* decimal = std::localeconv()->decimal_point;
    if (decimal && *decimal && std::strcmp(decimal, ".") != 0) {
      selected = locale;
      break;
    }
  }
  if (!selected) {
    bool restored = restoreLocale.restore();
    assert(restored);
    std::fprintf(stderr, "SKIP localeIndependentCss: no supported non-dot numeric locale\n");
    return;
  }

  const SourceSpan span;
  const OutputOptions options(SASS_STYLE_EXPANDED, 10);
  Number number(span, 1.5, "px");
  Inspect out(options);
  number.accept(&out);
  std::string rendered(out.buffer().c_str());

  SassCompiler* compiler = sass_make_compiler();
  SassImport* input = sass_make_content_import("a {x: 1.5px; y: -0.125em}", "input.scss");
  if (!compiler || !input) {
    if (input) sass_delete_import(input);
    if (compiler) sass_delete_compiler(compiler);
    bool restored = restoreLocale.restore();
    assert(restored && compiler && input);
    return;
  }
  sass_import_set_syntax(input, SASS_IMPORT_SCSS);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  int status = sass_compiler_get_status(compiler);
  const char* css = sass_compiler_get_output_string(compiler);
  std::string output = css ? css : "";
  sass_delete_compiler(compiler);
  bool restored = restoreLocale.restore();
  assert(restored);
  assert(rendered == "1.5px");
  assert(status == 0 && output == "a {\n  x: 1.5px;\n  y: -0.125em;\n}\n");
  std::fprintf(stderr, "PASS localeIndependentCss: %s\n", selected);
}

void invalidCssValues()
{
  struct Case { const char* source; const char* error; };
  const Case cases[] = {
    {"@use \"sass:meta\"; a {x: meta.get-module(\"meta\")}",
      "get-module(\"meta\") isn't a valid CSS value."},
    {"@use \"sass:meta\"; @mixin demo {} a {x: meta.get-mixin(\"demo\")}",
      "get-mixin(\"demo\") isn't a valid CSS value."}
  };
  for (const Case& test : cases) {
    SassCompiler* compiler = sass_make_compiler();
    SassImport* input = sass_make_content_import(test.source, "input.scss");
    assert(compiler && input);
    sass_import_set_syntax(input, SASS_IMPORT_SCSS);
    sass_compiler_set_suppress_stderr(compiler, true);
    sass_compiler_set_entry_point(compiler, input);
    sass_delete_import(input);
    sass_compiler_parse(compiler);
    sass_compiler_compile(compiler);
    sass_compiler_render(compiler);
    assert(sass_compiler_get_status(compiler) == 1);
    const SassError* error = sass_compiler_get_error(compiler);
    assert(error && std::strcmp(sass_error_get_string(error), test.error) == 0);
    sass_delete_compiler(compiler);
  }
}

void exceptionFormatting()
{
  const SourceSpan span;
  ValueFlatMapObj names(new ValueFlatMap());
  (*names)[EnvKey("extra")] = new Number(span, 1);
  Exception::TooFewArguments unexpected({}, names.ptr());
  assert(sass::string(unexpected.what()) == "No argument named $extra.");
}

void environmentOperations()
{
  Compiler compiler;
  EnvRoot& root = compiler.varRoot;
  const SourceSpan span;
  EnvRefs* internal = root.createInternalScope();
  EnvRef var = internal->createVariable(EnvKey("visitor-test-variable"));
  EnvRef fn = internal->createFunction(EnvKey("visitor-test-function"));
  EnvRef mix = internal->createMixin(EnvKey("visitor-test-mixin"));
  root.setVariable(var, new Number(span, 12), false);
  assert(root.getModVar(var.offset)->inspect() == "12");
  assert(root.getModFn(fn.offset) == root.getFunction(fn));
  assert(root.getModMix(mix.offset) == root.getMixin(mix));

  EnvRef invalid;
  root.setVariable(invalid, nullptr, false);
  root.setFunction(invalid, nullptr, false);
  root.setMixin(invalid, nullptr, false);
  assert(root.getVariable(var)->inspect() == "12");

  EnvRefs local(root, root.idxs, false, false, false);
  local.createVariable(EnvKey("local"));
  EnvScope scope(root, &local);
  sass::vector<EnvOffsets> offsets;
  captureEnvOffsets(offsets, &local);
  size_t old = local.varOffset;
  local.varOffset += 1;
  {
    EnvClosure closure(offsets);
    assert(local.varOffset == old);
  }
  assert(local.varOffset == old + 1);
  local.varOffset = old;
}

void extensionMedia()
{
  const SourceSpan span;
  ClassSelectorObj cls(new ClassSelector(span, ".a"));
  CompoundSelectorObj compound(new CompoundSelector(span, SimpleSelectors{SimpleSelectorObj(cls.ptr())}));
  ComplexSelectorObj complex(compound->wrapInComplex3());
  CssMediaQueryVectorObj media(new CssMediaQueryVector());
  media->push_back(CssMediaQueryObj(new CssMediaQuery(span, sass::string("screen"), sass::string(), StringVector())));
  CssMediaQueryVectorObj other(new CssMediaQueryVector());
  other->push_back(CssMediaQueryObj(new CssMediaQuery(span, sass::string("print"), sass::string(), StringVector())));
  ExtensionObj extension(new Extension(span, complex, cls, media));
  BackTraces traces;
  extension->assertCompatibleMediaContext(media, traces);
  bool threw = false;
  try { extension->assertCompatibleMediaContext(other, traces); }
  catch (const Exception::ExtendAcrossMedia& error) {
    threw = true;
    assert(sass::string(error.what()) == "You may not @extend selectors across media queries.");
  }
  assert(threw);
  extension->extender.assertCompatibleMediaContext(media, traces);
  threw = false;
  try { extension->extender.assertCompatibleMediaContext(other, traces); }
  catch (const Exception::ExtendAcrossMedia& error) {
    threw = true;
    assert(sass::string(error.what()) == "You may not @extend selectors across media queries.");
  }
  assert(threw);
  ExtensionObj unrestricted(new Extension(span, complex, cls));
  unrestricted->assertCompatibleMediaContext(other, traces);
  unrestricted->extender.assertCompatibleMediaContext(other, traces);
  ExtensionObj merged(new Extension(span, complex, cls));
  extension->merged = merged;
  ExtSet set;
  extension->AddAllTo(set);
  assert(set.size() == 2);
  extension->EraseAllFrom(set);
  assert(set.empty());
}
}

int main()
{
  TEST_BEGIN();
  TEST_RUN(replaceExpressions());
  TEST_RUN(inspectValues());
  TEST_RUN(visitorDispatch());
  TEST_RUN(compilerWarning());
  TEST_RUN(selectorWeaving());
  TEST_RUN(localeIndependentCss());
  TEST_RUN(invalidCssValues());
  TEST_RUN(exceptionFormatting());
  TEST_RUN(environmentOperations());
  TEST_RUN(extensionMedia());
  return TEST_END();
}
