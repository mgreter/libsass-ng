#include "content_helpers.h"
#include "../src/ast_fwd_decl.hpp"
#include "../src/ast_nodes.hpp"
#include "../src/ast_expressions.hpp"
#include "../src/ast_selectors.hpp"
#include "../src/ast_values.hpp"
#include "../src/compiler.hpp"
#include "../src/environment.hpp"
#include "../src/exceptions.hpp"
#include "../src/inspect.hpp"
#include "../src/output.hpp"

#include <sass.h>

#include <cassert>
#include <cstring>
#include <utility>

namespace {
using namespace Sass;

void astHelpers()
{
  const SassOperator operators[] = {
    OR, AND, EQ, NEQ, GT, GTE, LT, LTE, ADD, SUB, MUL, DIV, MOD, ASSIGN, IESEQ
  };
  const char* names[] = {
    "or", "and", "eq", "neq", "gt", "gte", "lt", "lte",
    "plus", "minus", "times", "div", "mod", "seq", "ieseq"
  };
  const char* separators[] = {
    "||", "&&", "==", "!=", ">", ">=", "<", "<=",
    "+", "-", "*", "/", "%", "=", "="
  };
  for (size_t i = 0; i < sizeof(operators) / sizeof(operators[0]); ++i) {
    assert(std::strcmp(sass_op_to_name(operators[i]), names[i]) == 0);
    assert(std::strcmp(sass_op_separator(operators[i]), separators[i]) == 0);
  }
  assert(std::strcmp(sass_list_separator(SASS_COMMA), ", ") == 0);
  assert(std::strcmp(sass_list_separator(SASS_SPACE), " ") == 0);
  assert(std::strcmp(sass_list_separator(SASS_DIV), " / ") == 0);
  assert(std::strcmp(sass_list_separator(SASS_UNDEF), "") == 0);

  const SourceSpan span;
  sass::vector<CssMediaQueryObj> queries;
  CssMediaQueryVector copied(queries);
  assert(copied.empty());
  CssMediaQueryVector moved(std::move(queries));
  assert(moved.empty());
}

void exceptionFormatting()
{
  const SourceSpan span;
  Number number(span, 2, "px");
  Exception::UnitMissing missing({}, number, "%");
  assert(std::strstr(missing.what(), "2px") != nullptr);
  assert(std::strstr(missing.what(), "%") != nullptr);
  assert(missing.traces.size() == 1);

  Exception::MixedParamGroups mixed({}, "RGB", StringVector{"hue", "alpha"});
  assert(sass::string(mixed.what()) ==
    "RGB parameters may not be passed along with hue or alpha parameters.");

  ValueFlatMap unknown;
  unknown[EnvKey("extra")] = new Number(span, 1);
  Exception::UnknownNamedArgument named({}, &unknown);
  assert(sass::string(named.what()) == "No argument named $extra.");

  Exception::TooFewArguments few({}, size_t(0), size_t(2));
  assert(sass::string(few.what()) == "2 arguments required, but only 0 were passed.");

  Exception::TardyAtRule tardy({}, "@use");
  assert(sass::string(tardy.what()) ==
    "@use rules must be written before any other rules.");
}

void forwardedEnvironmentLookup()
{
  Compiler compiler;
  EnvRoot& root = compiler.varRoot;
  EnvRefs* parent = root.createInternalScope();
  EnvRef forwarded = parent->createVariable(EnvKey("forwarded-value"));
  parent->createFunction(EnvKey("forwarded-function"));
  parent->createMixin(EnvKey("forwarded-mixin"));

  EnvRefs module(root, parent, false, false, false);
  module.through = "forwarded-";
  assert(module.findVarIdx(EnvKey("value")).offset == forwarded.offset);
  assert(module.findFnIdx(EnvKey("function")).isValid());
  assert(module.findMixIdx(EnvKey("mixin")).isValid());

  EnvRefs setter(root, parent, false, false, false);
  setter.forwards.push_back(parent);
  const SourceSpan span;
  EnvRef set = setter.setModVar(EnvKey("forwarded-value"),
    new Number(span, 3), false, span);
  assert(set.offset == forwarded.offset);
  assert(root.getModVar(forwarded.offset)->inspect() == "3");

  Number percent(span, 50, "%");
  assert(percent.checkPercent(compiler, "ratio", span) == &percent);
}

void expressionCalcFallback()
{
  const SourceSpan span;
  ExpressionObj operand(new NumberExpression(span, new Number(span, 2)));
  ExpressionObj logicalNot(new UnaryOpExpression(span, UnaryOpType::NOT, operand));
  FunctionExpressionObj calculation(logicalNot->toCalc());
  assert(calculation && calculation->arguments()->positional().size() == 1);
  const UnaryOpExpression* copied =
    calculation->arguments()->positional()[0]->isaUnaryOpExpression();
  assert(copied && copied != logicalNot->isaUnaryOpExpression());
  assert(copied->optype() == UnaryOpType::NOT);
}

class ReachableOutput : public Output {
public:
  using Output::Output;
  void hoist(CssNode* node) { imports.emplace_back(node); }
};

void emitterAndOutputPaths()
{
  const SourceSpan span;
  OutputOptions options(SASS_STYLE_EXPANDED, 10);
  Inspect emitter(options);
  const sass::string whitespace("first\n \t\n");
  emitter.indent_comment(whitespace, 0);
  assert(emitter.buffer() == whitespace);
  assert(emitter.get_buffer() == whitespace);

  const OutputOptions compactOptions(SASS_STYLE_COMPACT, 10);
  Inspect compact(compactOptions);
  compact.indentation = 1;
  compact.append_string("x");
  compact.append_delimiter();
  assert(compact.scheduled_space == 1);

  ReachableOutput output(options);
  output.hoist(new CssImport(span, sass::string("theme.css"), sass::string()));
  OutputBuffer rendered = output.getBuffer();
  assert(rendered.buffer.find("@import") != sass::string::npos);
}

struct ImportState { int calls = 0; };

SassImportList* importStylesheet(const char* url, SassImporter* importer,
  SassCompiler*)
{
  assert(std::strcmp(url, "virtual") == 0);
  ImportState* state = static_cast<ImportState*>(sass_importer_get_cookie(importer));
  ++state->calls;
  SassImportList* imports = sass_make_import_list();
  SassImport* result = test_owned_import("virtual", "memory/_virtual.scss",
    sass_copy_c_string("/* imported */\n"
      "@import url(\"child.css\");\n"
      "@media screen { a { color: red; } }\n"
      "@supports (display: grid) { b { display: grid; } }\n"
      "@font-face { font-family: demo; }"), nullptr, SASS_IMPORT_SCSS);
  assert(imports && result);
  sass_import_list_push(imports, result);
  return imports;
}

void importedCssReachability()
{
  ImportState state;
  SassCompiler* compiler = sass_make_compiler();
  SassImport* input = test_content_import("@import \"virtual\";", "entry.scss");
  SassImporter* importer = sass_make_importer(importStylesheet, 4.25, &state);
  assert(compiler && input && importer);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_add_custom_importer(compiler, importer);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  assert(state.calls == 1);
  const char* css = sass_compiler_get_output_string(compiler);
  assert(css && std::strstr(css, "@supports") && std::strstr(css, "@font-face"));
  sass_delete_compiler(compiler);
}

void privateForwardedMemberDiagnostic()
{
  Compiler compiler;
  EnvRoot& root = compiler.varRoot;
  EnvRefs* forwarded = root.createInternalScope();
  forwarded->createVariable(EnvKey("-secret"));
  EnvRefs scope(root, nullptr, false, false, false);
  scope.forwards.push_back(forwarded);
  bool rejected = false;
  try {
    scope.findVarIdx(EnvKey("-secret"));
  }
  catch (const Exception::ParserException& error) {
    rejected = true;
    assert(std::strstr(error.what(), "Private members can't be accessed") != nullptr);
  }
  assert(rejected);
}

void inspectReachableValues()
{
  const SourceSpan span;
  const OutputOptions options(SASS_STYLE_EXPANDED, 10);
  Inspect rgb(options);
  ColorObj color(Color::rgb(span, 12, 34, 56, 1));
  color->accept(&rgb);
  assert(rgb.buffer() == "#0c2238");

  Inspect commaArray(options);
  commaArray.in_declaration = false;
  commaArray.in_comma_array = true;
  SimpleSelectorObj a(new ClassSelector(span, ".a"));
  SimpleSelectorObj b(new ClassSelector(span, ".b"));
  CompoundSelectorObj compoundA(new CompoundSelector(span, SimpleSelectors{a}));
  CompoundSelectorObj compoundB(new CompoundSelector(span, SimpleSelectors{b}));
  ComplexSelectors selectors;
  selectors.emplace_back(compoundA->wrapInComplex3());
  selectors.emplace_back(compoundB->wrapInComplex3());
  SelectorListObj list(new SelectorList(span, std::move(selectors)));
  list->accept(&commaArray);
  assert(commaArray.buffer().find('(') == 0);
  assert(commaArray.buffer().find(".a, .b)") != sass::string::npos);

  Number exponentUnit(span, 1, "e-2");
  Inspect unit(options);
  exponentUnit.accept(&unit);
  assert(unit.buffer() == "1\\65 -2");

  Number shortExponentUnit(span, 1, "e-");
  Inspect shortUnit(options);
  shortExponentUnit.accept(&shortUnit);
  assert(!shortUnit.buffer().empty());

  Inspect postLineBreak(options);
  CompoundSelectorObj brokenLine(new CompoundSelector(span,
    SimpleSelectors{a}, true));
  brokenLine->accept(&postLineBreak);
  assert(postLineBreak.scheduled_linefeed != 0);

  CalculationObj calculation(new Calculation(span, "calc",
    sass::vector<AstNodeObj>{AstNodeObj(new CalcOperation(span, ADD,
      new Number(span, 1), new Number(span, 2)))}));
  Inspect calc(options);
  calculation->accept(&calc);
  assert(calc.buffer().find("calc(") == 0);

  CssNodeVector supportChildren;
  supportChildren.emplace_back(new CssDeclaration(span, "display",
    new String(span, "grid")));
  CssSupportsRuleObj supports(new CssSupportsRule(span, nullptr,
    ValueObj(new Number(span, 1)), std::move(supportChildren)));
  Inspect supportsOut(options);
  supports->accept(&supportsOut);
  assert(supportsOut.buffer().find("@supports") == 0);
  assert(supportsOut.buffer().find('1') != sass::string::npos);

  OutputOptions compressedOptions(SASS_STYLE_COMPRESSED, 10);
  Inspect compressedSupports(compressedOptions);
  supports->accept(&compressedSupports);
  assert(compressedSupports.buffer().find("@supports") == 0);
}
}

int main()
{
  TEST_BEGIN();
  TEST_RUN(astHelpers());
  TEST_RUN(exceptionFormatting());
  TEST_RUN(forwardedEnvironmentLookup());
  TEST_RUN(expressionCalcFallback());
  TEST_RUN(emitterAndOutputPaths());
  TEST_RUN(importedCssReachability());
  TEST_RUN(privateForwardedMemberDiagnostic());
  TEST_RUN(inspectReachableValues());
  return TEST_END();
}
