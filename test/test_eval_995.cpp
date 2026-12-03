#include "content_helpers.h"
#include "../src/ast_values.hpp"
#include "../src/ast_expressions.hpp"
#include "../src/ast_imports.hpp"
#include "../src/ast_statements.hpp"
#include "../src/compiler.hpp"
#include "../src/eval.hpp"
#include "../src/exceptions.hpp"
#include "../src/logger.hpp"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <typeinfo>
#include <sass.h>

using namespace Sass;

class CalculationCheckEval : public Eval {
public:
  CalculationCheckEval(Compiler& compiler, Logger& logger) : Eval(compiler, logger) {}
  using Eval::_checkAdjacentCalculationValues;
};

static void test_standalone_statement_errors()
{
  SourceSpan span = SourceSpan::internal32("eval-995");
  Compiler compiler;
  Logger logger;
  Eval eval(compiler, logger);
  CallableSignatureObj signature = SASS_MEMORY_NEW(CallableSignature, span);
  ContentBlockObj content = SASS_MEMORY_NEW(ContentBlock, SourceSpan(span), signature.ptr());
  bool caught = false;
  try { ValueObj result = content->accept(&eval); }
  catch (const std::runtime_error& error) {
    caught = true;
    assert(typeid(error) == typeid(std::runtime_error));
    assert(std::strcmp(error.what(), "Evaluation handles @include and its content block together.") == 0);
  }
  assert(caught);

  ImportRuleObj imports = SASS_MEMORY_NEW(ImportRule, span);
  imports->append(SASS_MEMORY_NEW(ImportBase, span));
  caught = false;
  try { ValueObj result = imports->accept(&eval); }
  catch (const std::runtime_error& error) {
    caught = true;
    assert(typeid(error) == typeid(std::runtime_error));
    assert(std::strcmp(error.what(), "undefined behavior") == 0);
  }
  assert(caught);
}

static void test_mixin_callable_contract()
{
  SourceSpan span = SourceSpan::internal32("eval-995");
  Compiler compiler;
  Logger logger;
  Eval eval(compiler, logger);
  EnvKey name(sass::string("example"));
  CallableSignatureObj signature = SASS_MEMORY_NEW(CallableSignature, span);
  CallableArgumentsObj args = SASS_MEMORY_NEW(CallableArguments, span, ExpressionVector(), nullptr);
  CallableDeclarationObj rule = SASS_MEMORY_NEW(FunctionRule, SourceSpan(span), name, signature.ptr());
  UserDefinedCallableObj function = SASS_MEMORY_NEW(UserDefinedCallable, span, name, rule);
  PlainCssCallableObj cssFunction = SASS_MEMORY_NEW(PlainCssCallable, span, name);
  Callable* callables[] = { function.ptr(), cssFunction.ptr() };
  const char* messages[] = { "Include doesn't reference a mixin!", "Mixin has no callable associated." };
  for (size_t i = 0; i < 2; ++i) {
    bool caught = false;
    try { ValueObj result = eval.applyMixin(span, name, callables[i], nullptr, args); }
    catch (const Exception::RuntimeException& error) {
      caught = true;
      assert(typeid(error) == typeid(Exception::RuntimeException));
      assert(std::strcmp(error.what(), messages[i]) == 0);
    }
    assert(caught);
  }
}

static void test_adjacent_calculation_contract()
{
  SourceSpan span = SourceSpan::internal32("eval-995");
  Compiler compiler;
  Logger logger;
  CalculationCheckEval eval(compiler, logger);
  const UnaryOpType ops[] = { UnaryOpType::PLUS, UnaryOpType::MINUS, UnaryOpType::NOT };
  for (UnaryOpType op : ops) {
    NumberObj first = SASS_MEMORY_NEW(Number, span, 1);
    NumberObj second = SASS_MEMORY_NEW(Number, span, 2);
    ExpressionObj lhs = SASS_MEMORY_NEW(NumberExpression, span, first.ptr());
    ExpressionObj operand = SASS_MEMORY_NEW(NumberExpression, span, second.ptr());
    ExpressionObj rhs = SASS_MEMORY_NEW(UnaryOpExpression, span, op, operand);
    ListExpressionObj list = SASS_MEMORY_NEW(ListExpression, SourceSpan(span), SASS_SPACE);
    list->append(lhs);
    list->append(rhs);
    ValueVector values;
    values.push_back(lhs->accept(&eval));
    values.push_back(rhs->accept(&eval));
    bool caught = false;
    try { eval._checkAdjacentCalculationValues(values, list); }
    catch (const Exception::OpNotCalcSafe& error) {
      caught = true;
      assert(typeid(error) == typeid(Exception::OpNotCalcSafe));
      assert(std::strcmp(error.what(), "\"+\" and \"-\" must be surrounded by whitespace in calculations.") == 0);
    }
    assert(caught == (op != UnaryOpType::NOT));
  }
}

static void test_interpolated_values()
{
  SourceSpan span = SourceSpan::internal32("eval-995");
  Compiler compiler;
  Logger logger;
  Eval eval(compiler, logger);
  InterpolationObj text = SASS_MEMORY_NEW(Interpolation, span);
  text->append(SASS_MEMORY_NEW(ItplString, span, sass::string("prefix-")));
  text->append(SASS_MEMORY_NEW(String, span, "text", true));
  text->append(SASS_MEMORY_NEW(Number, span, 42));
  StringExpressionObj expression = SASS_MEMORY_NEW(StringExpression, SourceSpan(span), text, true);
  ValueObj result = expression->accept(&eval);
  assert(result->isaString());
  assert(result->isaString()->value() == "prefix-text42");
  assert(result->isaString()->hasQuotes());
}

static void write_fixture(const char* path, const char* text)
{
  FILE* file = std::fopen(path, "wx");
  if (!file) std::abort();
  const int written = std::fputs(text, file);
  const int closed = std::fclose(file);
  if (written < 0 || closed != 0) std::abort();
}

static void test_forwarded_prefix_mismatch()
{
  const char* a = "_eval-995-a.scss";
  const char* b = "_eval-995-b.scss";
  write_fixture(a, "@if false {$x: 1}");
  write_fixture(b, "@forward \"eval-995-a\" as pre-*;");
  const char* source = "@use \"eval-995-b\" as *; @mixin set {$wrong: 3 !global} @include set; z{v:$wrong}";
  const char* warning =
    "DEPRECATION WARNING [new-global] on line 1, column 37 of probe.scss:\n"
    "As of LibSass 5.0.0, !global assignments won't be able to declare new variables.\n\n"
    "Recommendation: add `$wrong: null` at the stylesheet root.\n\n"
    "  ,\n"
    "1 | @use \"eval-995-b\" as *; @mixin set {$wrong: 3 !global} @include set; z{v:$wrong}\n"
    "  |                                     ^^^^^^^^^^^^^^^^^\n"
    "  '\n"
    "    probe.scss 1:37  set()\n"
    "  ,\n"
    "1 | @use \"eval-995-b\" as *; @mixin set {$wrong: 3 !global} @include set; z{v:$wrong}\n"
    "  |                                                        ^^^^^^^^^^^^\n"
    "  '\n"
    "    probe.scss 1:56  root stylesheet\n\n";
  SassCompiler* compiler = sass_make_compiler();
  SassImport* input = test_content_import(source, "probe.scss");
  assert(compiler && input);
  sass_compiler_set_suppress_stderr(compiler, 1);
  sass_compiler_set_logger_colors(compiler, 0);
  sass_compiler_set_logger_unicode(compiler, 0);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  const char* output = sass_compiler_get_output_string(compiler);
  const char* warnings = sass_compiler_get_warn_string(compiler);
  assert(output && std::strcmp(output, "z {\n  v: 3;\n}\n") == 0);
  assert(warnings && std::strcmp(warnings, warning) == 0);
  sass_delete_compiler(compiler);
  if (std::remove(a) != 0 || std::remove(b) != 0) std::abort();
}

static void test_forwarded_prefix_without_declaration()
{
  const char* a = "_eval-995-a.scss";
  const char* b = "_eval-995-b.scss";
  write_fixture(a, "@if false {$x: 1} @else {$y: 2} @while false {$z: 1}");
  write_fixture(b, "@forward \"eval-995-a\" as pre-*;");
  const char* source = "@use \"eval-995-b\" as *; @mixin set {$pre-other: 3 !global} @include set; z{v:$pre-other}";
  const char* warning =
    "DEPRECATION WARNING [new-global] on line 1, column 37 of probe.scss:\n"
    "As of LibSass 5.0.0, !global assignments won't be able to declare new variables.\n\n"
    "Recommendation: add `$pre-other: null` at the stylesheet root.\n\n"
    "  ,\n"
    "1 | @use \"eval-995-b\" as *; @mixin set {$pre-other: 3 !global} @include set; z{v:$pre-other}\n"
    "  |                                     ^^^^^^^^^^^^^^^^^^^^^\n"
    "  '\n"
    "    probe.scss 1:37  set()\n"
    "  ,\n"
    "1 | @use \"eval-995-b\" as *; @mixin set {$pre-other: 3 !global} @include set; z{v:$pre-other}\n"
    "  |                                                            ^^^^^^^^^^^^\n"
    "  '\n"
    "    probe.scss 1:60  root stylesheet\n\n";
  SassCompiler* compiler = sass_make_compiler();
  SassImport* input = test_content_import(source, "probe.scss");
  assert(compiler && input);
  sass_compiler_set_suppress_stderr(compiler, 1);
  sass_compiler_set_logger_colors(compiler, 0);
  sass_compiler_set_logger_unicode(compiler, 0);
  sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) == 0);
  const char* output = sass_compiler_get_output_string(compiler);
  const char* warnings = sass_compiler_get_warn_string(compiler);
  assert(output && std::strcmp(output, "z {\n  v: 3;\n}\n") == 0);
  assert(warnings && std::strcmp(warnings, warning) == 0);
  sass_delete_compiler(compiler);
  if (std::remove(a) != 0 || std::remove(b) != 0) std::abort();
}

static void test_forward_already_loaded_with_config()
{
  const char* path = "_eval-995-config.scss";
  write_fixture(path, "$x: 1 !default; $y: 2 !default;");
  SassCompiler* compiler = sass_make_compiler();
  SassImport* input = test_content_import(
    "@use \"eval-995-config\"; @forward \"eval-995-config\" with ($y: 3);", "config-entry.scss");
  assert(compiler && input);
  sass_compiler_set_suppress_stderr(compiler, 1);
  sass_compiler_set_entry_point(compiler, input);
  sass_delete_import(input);
  sass_compiler_parse(compiler);
  sass_compiler_compile(compiler);
  sass_compiler_render(compiler);
  const SassError* error = sass_compiler_get_error(compiler);
  assert(sass_compiler_get_status(compiler) == 1 && error);
  assert(std::strcmp(sass_error_get_string(error),
    "This module was already loaded, so it can't be configured using \"with\".") == 0);
  assert(sass_compiler_get_warn_string(compiler) == nullptr);
  sass_delete_compiler(compiler);
  if (std::remove(path) != 0) std::abort();
}

int main()
{
  TEST_BEGIN();
  TEST_RUN(test_standalone_statement_errors());
  TEST_RUN(test_mixin_callable_contract());
  TEST_RUN(test_adjacent_calculation_contract());
  TEST_RUN(test_interpolated_values());
  TEST_RUN(test_forwarded_prefix_mismatch());
  TEST_RUN(test_forwarded_prefix_without_declaration());
  TEST_RUN(test_forward_already_loaded_with_config());
  return TEST_END();
}
