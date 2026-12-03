#include "../src/ast_values.hpp"
#include "../src/ast_colors.hpp"
#include "../src/ast_expressions.hpp"
#include "../src/calculation.hpp"
#include "../src/compiler.hpp"
#include "../src/eval.hpp"
#include "../src/exceptions.hpp"
#include "../src/logger.hpp"

#include <cassert>
#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>

using namespace Sass;

static SourceSpan span() { return SourceSpan::internal32("native-value-test"); }
static EnvKey key(const char* name) { return EnvKey(sass::string(name)); }

template <class F> static void throws_with(F f, const char* text)
{
  bool caught = false;
  try { f(); }
  catch (const std::exception& e) {
    caught = true;
    assert(std::string(e.what()).find(text) != std::string::npos);
  }
  assert(caught);
}

static Value* builtin_callback(FN_PROTOTYPE)
{
  (void)pstate; (void)arguments; (void)compiler; (void)eval; (void)global;
  return nullptr;
}

static SassValue* external_callback(SassValue* value, SassCompiler*, void*)
{
  return value;
}

static void test_units()
{
  const UnitType types[] = { PT, PC, MM, CM, INCH, QMM, MSEC, GRAD, RAD, TURN, KHERTZ, DPCM, DPPX };
  const char* names[] = { "pt", "pc", "mm", "cm", "in", "q", "ms", "grad", "rad", "turn", "kHz", "dpcm", "dppx" };
  for (size_t i = 0; i < sizeof(types) / sizeof(types[0]); ++i)
    assert(sass::string(unit_to_string(types[i])) == names[i]);

  int a = 1, b = -2;
  double factor = reduce_units("s", "ms", a, b);
  assert(a == 0 && b == -1 && std::abs(factor - .001) < 1e-12);
  a = 2; b = -1;
  factor = reduce_units("s", "ms", a, b);
  assert(a == 1 && b == 0 && std::abs(factor - .001) < 1e-12);
  a = 1; b = -1; assert(reduce_units("s", "s", a, b) == 0 && a == 1 && b == -1);
  a = 0; b = -1; assert(reduce_units("s", "ms", a, b) == 0);
  a = 1; b = 0; assert(reduce_units("s", "ms", a, b) == 0);
  a = 1; b = -1; assert(reduce_units("foo", "ms", a, b) == 0);
  assert(reduce_units("s", "foo", a, b) == 0);
  assert(reduce_units("s", "px", a, b) == 0);

  Units compound("px*em/s");
  assert(compound.unit2() == "px * 1em / 1s");
  assert(compound.unitSuggestion("x", "rem") == "calc($x * 1s / 1px / 1em * 1rem)");
  assert(!compound.isOnlyOfUnit("px"));
  Units px("px"), cm("cm"), sec("s"), inverse("px/s");
  assert(px.isOnlyOfUnit("px") && !px.isOnlyOfUnit("cm"));
  assert(px.isComparableTo(cm));
  assert(!px.isComparableTo(sec) && !px.isComparableTo(inverse));
  assert(!px.isComparableTo(Units()));
  Units denom("px/ms");
  denom.normalize();
  assert(denom.denominators.size() == 1 && denom.denominators[0] == "s");
}

static void test_values()
{
  Logger logger;
  SourceSpan s = span();
  CustomError error(s, "bad"), otherError(s, "worse");
  CustomError errorCopy(&error);
  CustomWarning warning(s, "bad"), otherWarning(s, "worse");
  CustomWarning warningCopy(&warning);
  assert(error == static_cast<const Value&>(errorCopy));
  assert(!(error == static_cast<const Value&>(otherError)));
  assert(!(error == static_cast<const Value&>(warning)));
  assert(warning == static_cast<const Value&>(warningCopy));
  assert(!(warning == static_cast<const Value&>(otherWarning)));
  assert(!(warning == static_cast<const Value&>(error)));
  throws_with([&] { error.accept(static_cast<ValueVisitor<void>*>(nullptr)); }, "not implemented");
  throws_with([&] { error.accept(static_cast<ValueVisitor<Value*>*>(nullptr)); }, "not implemented");
  throws_with([&] { warning.accept(static_cast<ValueVisitor<void>*>(nullptr)); }, "not implemented");
  throws_with([&] { warning.accept(static_cast<ValueVisitor<Value*>*>(nullptr)); }, "not implemented");

  Null nil(s), nilCopy(&nil);
  Boolean yes(s, true), yesCopy(&yes);
  assert(nil == static_cast<const Value&>(nilCopy));
  assert(yes == static_cast<const Value&>(yesCopy));
  throws_with([&] { yes.simplify(logger); }, "can't be used in a calculation");
  String quoted(s, "text", true);
  throws_with([&] { quoted.simplify(logger); }, "Quoted string");

  ValueObj n1 = SASS_MEMORY_NEW(Number, s, 2.0, "px");
  ValueObj n2 = SASS_MEMORY_NEW(Number, s, 3.0, "px");
  sass::vector<AstNodeObj> args;
  args.push_back(n1.ptr());
  Calculation calc(s, "min", std::move(args));
  Calculation calcCopy(&calc);
  assert(calc == static_cast<const Value&>(calcCopy));
  assert(calc.hash() == calcCopy.hash());
  ValueObj identifier = SASS_MEMORY_NEW(String, s, "foobar");
  sass::vector<AstNodeObj> calcArgs{identifier.ptr()};
  Calculation simpleCalc(s, "calc", std::move(calcArgs));
  assert(simpleCalc.simplify(logger) == identifier.ptr());
  CalcOperation op(s, SassOperator::ADD, n1.ptr(), n2.ptr());
  CalcOperation opCopy(&op);
  assert(op == static_cast<const Value&>(opCopy));
  assert(op.hash() == opCopy.hash());

  ValueFlatMap* keywords = SASS_MEMORY_NEW0(ValueFlatMap);
  (*keywords)[key("x")] = n1;
  const ValueVector values{n1};
  ArgumentList list(s, SASS_COMMA, values, keywords);
  assert(!list.wereKeywordsAccessed() && !list.hasAllKeywordsConsumed());
  ArgumentList listCopy(&list);
  assert(!listCopy.wereKeywordsAccessed());
  assert(listCopy.keywords()->count(key("x")) == 1);
  assert(listCopy.hasAllKeywordsConsumed());
  assert(!list.wereKeywordsAccessed());

  ModuleRef module(s, nullptr, nullptr, nullptr), moduleCopy(&module);
  assert(module == static_cast<const Value&>(moduleCopy));
  assert(!(module == static_cast<const Value&>(yes)));
  assert(module.hash() == moduleCopy.hash());

  Number unitless(s, 4), unitful(s, 4, "px"), divisor(s, 3);
  unitless.assertNoUnits(logger);
  throws_with([&] { unitful.assertNoUnits(logger); }, "no units");
  NumberObj remainder = unitless.remainder(&divisor, logger, s);
  assert(remainder->value() == 1);
  Number five(s, 5), negativeFive(s, -5), three(s, 3);
  assert(five.remainder(&three, logger, s)->value() == 2);
  assert(negativeFive.remainder(&three, logger, s)->value() == -2);
  assert(negativeFive.modulo(&three, logger, s)->value() == 1);
  bool invalidStrategy = false;
  try { unitless.roundWithStep(&divisor, Round::OTHER); }
  catch (const char* message) { invalidStrategy = std::string(message) == "Invalid rounding strategy"; }
  assert(invalidStrategy);
  Number minus(s, -6);
  NumberObj opposite = minus.remainder(&divisor, logger, s);
  assert(opposite->value() == 0 && std::signbit(opposite->value()));
  Number plus(s, 6);
  NumberObj positiveZero = plus.remainder(&divisor, logger, s);
  assert(positiveZero->value() == 0 && !std::signbit(positiveZero->value()));
  throws_with([&] { unitless.remainder(&yes, logger, s); }, "Undefined operation");
  Number compound(s, 1, "px/s"), seconds(s, 1, "s");
  ValueObj combined = unitless.plus(&compound, logger, s);
  assert(combined->isaNumber() && combined->isaNumber()->value() == 5);
  assert(combined->isaNumber()->unit() == "px/s");
  throws_with([&] { compound.greaterThanOrEquals(&seconds, logger, s); }, "incompatible");
  throws_with([&] { compound.lessThanOrEquals(&seconds, logger, s); }, "incompatible");
  ColorObj color = Color::rgb(s, 10.0, 20.0, 30.0, 0.5);
  throws_with([&] { unitless.minus(color, logger, s); }, "Undefined operation");
  throws_with([&] { color->remainder(&unitless, logger, s); }, "Undefined operation");
  String suffix(s, "suffix");
  ValueObj colorText = color->minus(&suffix, logger, s);
  assert(colorText->isaString() && colorText->toString().find("suffix") != sass::string::npos);
  ValueObj calcText = calc.minus(&suffix, logger, s);
  assert(calcText->isaString() && calcText->toString().find("suffix") != sass::string::npos);
  NumberObj slash = SASS_MEMORY_NEW(Number, s, 0.5);
  slash->lhsAsSlash(SASS_MEMORY_NEW(Number, s, 1));
  slash->rhsAsSlash(SASS_MEMORY_NEW(Number, s, 2));
  assert(slash->hasAsSlash());
  assert(slash->withoutSlash() == slash.ptr() && !slash->hasAsSlash());
}

static void test_callables()
{
  SourceSpan s = span();
  sass::vector<ArgumentObj> params;
  params.push_back(SASS_MEMORY_NEW(Argument, s, key("first"), ExpressionObj()));
  CallableSignatureObj signature = SASS_MEMORY_NEW(CallableSignature, SourceSpan(s), std::move(params), key("rest"));
  assert(signature->maxArgs() == 2 && !signature->isEmpty());
  assert(signature->hash() == signature->hash());
  CallableSignature constRest(s, sass::vector<ArgumentObj>(), key("rest"));
  assert(!constRest.isEmpty() && constRest.maxArgs() == 1);
  CallableSignatureObj single = SASS_MEMORY_NEW(CallableSignature, s, sass::vector<ArgumentObj>{ SASS_MEMORY_NEW(Argument, s, key("first"), ExpressionObj()) }, EnvKey());
  ValueObj value = SASS_MEMORY_NEW(Number, s, 5);
  ValueFlatMapObj named = SASS_MEMORY_NEW0(ValueFlatMap);
  (*named)[key("first")] = value;
  BackTraces traces;
  throws_with([&] { single->verify(1, named, s, traces); }, "passed both by position and by name");
  (*named)[key("unexpected")] = value;
  throws_with([&] { single->verify(0, named, s, traces); }, "No argument named $unexpected");
  assert(named->count(key("first")) == 0 && named->count(key("unexpected")) == 1);

  CallableArguments empty(s, ExpressionVector(), nullptr);
  assert(empty.isEmpty());
  ExpressionVector exprs; exprs.push_back(SASS_MEMORY_NEW(ValueExpression, s, value));
  CallableArguments nonempty(s, std::move(exprs), nullptr);
  assert(!nonempty.isEmpty());
  ValueVector positions; positions.push_back(value);
  ValueFlatMap* resultsNames = SASS_MEMORY_NEW0(ValueFlatMap);
  (*resultsNames)[key("named")] = value;
  ArgumentResults results(std::move(positions), resultsNames, SASS_COMMA);
  ArgumentResults moved(std::move(results));
  assert(moved.positional().size() == 1 && moved.hasNamed(key("named")) && moved.separator() == SASS_COMMA);
  ArgumentResults assigned; assigned = std::move(moved);
  assert(assigned.positional().size() == 1 && assigned.hasNamed(key("named")));
  ArgumentResults copied; copied = assigned;
  assert(copied.positional().size() == 1 && copied.hasNamed(key("named")) && copied.separator() == SASS_COMMA);

  CallableObj one = SASS_MEMORY_NEW(BuiltInCallable, key("native_fn"), single.ptr(), &builtin_callback);
  CallableObj same = SASS_MEMORY_NEW(BuiltInCallable, key("native-fn"), single.ptr(), &builtin_callback);
  CallableObj css = SASS_MEMORY_NEW(PlainCssCallable, s, key("native-fn"));
  CallableObj cssSame = SASS_MEMORY_NEW(PlainCssCallable, s, key("native_fn"));
  CallableObj cssOther = SASS_MEMORY_NEW(PlainCssCallable, s, key("other"));
  assert(*one == *same && one->hash() == same->hash());
  assert(!(*one == *css));
  assert(*css == *cssSame && css->hash() == cssSame->hash());
  assert(!(*css == *cssOther) && !(*css == *one));
  Compiler compiler; Logger logger; Eval eval(compiler, logger);
  ValueObj plainResult = css->execute(eval, &empty, s);
  assert(plainResult->isaString() && plainResult->isaString()->value() == "native-fn()");
  const EnvKey namedKey = key("arg");
  empty.addNamed(namedKey, SASS_MEMORY_NEW(ValueExpression, s, value));
  throws_with([&] { css->execute(eval, &empty, s); }, "don't support keyword arguments");
  SassFnPairs overloads; overloads.push_back(SassFnPair(single, &builtin_callback));
  CallableObj group = SASS_MEMORY_NEW(BuiltInCallables, key("native_fn"), overloads);
  CallableObj groupSame = SASS_MEMORY_NEW(BuiltInCallables, key("native-fn"), overloads);
  CallableObj groupOther = SASS_MEMORY_NEW(BuiltInCallables, key("other"), overloads);
  assert(*group == *groupSame && group->hash() == groupSame->hash());
  assert(!(*group == *groupOther) && !(*group == *one));
  CallableObj external = SASS_MEMORY_NEW(ExternalCallable, key("external"), single.ptr(), &external_callback);
  CallableObj externalSame = SASS_MEMORY_NEW(ExternalCallable, key("external"), single.ptr(), &external_callback);
  CallableObj externalOther = SASS_MEMORY_NEW(ExternalCallable, key("other"), single.ptr(), &external_callback);
  assert(*external == *externalSame && external->hash() == externalSame->hash());
  assert(!(*external == *externalOther) && !(*external == *one));
  CallableDeclarationObj declaration = SASS_MEMORY_NEW(FunctionRule, SourceSpan(s), key("user"), single.ptr());
  CallableObj user = SASS_MEMORY_NEW(UserDefinedCallable, s, key("user"), declaration);
  CallableObj userSame = SASS_MEMORY_NEW(UserDefinedCallable, s, key("user"), declaration);
  assert(*user == *userSame && user->hash() == userSame->hash());
  assert(!(*user == *one));

  Function fn(s, one, true), fnCopy(&fn);
  assert(fn == static_cast<const Value&>(fnCopy) && fnCopy.global());
  assert(!(fn == static_cast<const Value&>(*value)));
  Mixin mixin(s, one.ptr()), mixinCopy(&mixin);
  assert(mixin == static_cast<const Value&>(mixinCopy));
  assert(mixin.hash() == mixinCopy.hash());
  assert(!(mixin == static_cast<const Value&>(*value)));
}

static void test_calculations()
{
  SourceSpan s = span(); Logger logger;
  ValueObj a = SASS_MEMORY_NEW(Number, s, 1);
  ValueObj b = SASS_MEMORY_NEW(Number, s, 2);
  ValueObj c = SASS_MEMORY_NEW(Number, s, 3);
  ValueObj d = SASS_MEMORY_NEW(Number, s, 4);
  ValueVector none, one{a}, four{a,b,c,d};
  throws_with([&] { Calc::calc_clamp(logger, s, none); }, "Missing argument");
  throws_with([&] { Calc::calc_clamp(logger, s, four); }, "Only 3 arguments");
  throws_with([&] { Calc::calc_round(logger, s, none); }, "Missing argument");
  throws_with([&] { Calc::calc_round(logger, s, four); }, "Only 3 arguments");
  throws_with([&] { Calc::calc_size(logger, s, none); }, "Missing argument");
  throws_with([&] { Calc::calc_size(logger, s, one); }, "arguments");
  throws_with([&] { Calc::calc_size(logger, s, four); }, "arguments");
  throws_with([&] { Calc::execute(logger, s, Calc::OTHER, none); }, "Bad calc CFN");
  ValueObj up = SASS_MEMORY_NEW(String, s, "up");
  ValueObj variable = SASS_MEMORY_NEW(String, s, "var(--step)");
  ValueVector rounding{up, a, variable};
  ValueObj result = Calc::calc_round(logger, s, rounding);
  assert(result->isaCalculation() && result->toString() == "round(up, 1, var(--step))");
  ValueObj unknown = SASS_MEMORY_NEW(String, s, "unknown");
  rounding[0] = unknown;
  result = Calc::calc_round(logger, s, rounding);
  assert(result->isaCalculation() && result->toString() == "round(unknown, 1, var(--step))");
  ValueVector absArgs{variable};
  result = Calc::calc_abs(logger, s, absArgs);
  assert(result->isaCalculation() && result->toString() == "abs(var(--step))");
  ValueObj px = SASS_MEMORY_NEW(Number, s, 1, "px");
  ValueObj em = SASS_MEMORY_NEW(Number, s, 2, "em");
  ValueVector mixed{px, em};
  result = Calc::calc_min(logger, s, mixed);
  assert(result->isaCalculation() && result->toString() == "min(1px, 2em)");
  result = Calc::calc_max(logger, s, mixed);
  assert(result->isaCalculation() && result->toString() == "max(1px, 2em)");
  throws_with([&] { Calc::calc_mod(logger, s, mixed); }, "incompatible");
  throws_with([&] { Calc::calc_rem(logger, s, mixed); }, "incompatible");
  throws_with([&] { Calc::calc_hypot(logger, s, mixed); }, "incompatible");
  ValueVector symbolic{unknown, a};
  result = Calc::calc_min(logger, s, symbolic);
  assert(result->isaCalculation() && result->toString() == "min(unknown, 1)");
  result = Calc::calc_max(logger, s, symbolic);
  assert(result->isaCalculation() && result->toString() == "max(unknown, 1)");
  ValueVector positiveRem{SASS_MEMORY_NEW(Number, s, 5), SASS_MEMORY_NEW(Number, s, 3)};
  result = Calc::calc_rem(logger, s, positiveRem);
  assert(result->isaNumber() && result->isaNumber()->value() == 2);
  ValueVector negativeRem{SASS_MEMORY_NEW(Number, s, -5), SASS_MEMORY_NEW(Number, s, 3)};
  result = Calc::calc_rem(logger, s, negativeRem);
  assert(result->isaNumber() && result->isaNumber()->value() == -2);
  ValueVector negativeZeroRem{SASS_MEMORY_NEW(Number, s, -6), SASS_MEMORY_NEW(Number, s, 3)};
  result = Calc::calc_rem(logger, s, negativeZeroRem);
  assert(result->isaNumber() && result->isaNumber()->value() == 0 &&
    std::signbit(result->isaNumber()->value()));
  ValueVector negativeMod{SASS_MEMORY_NEW(Number, s, -5), SASS_MEMORY_NEW(Number, s, 3)};
  result = Calc::calc_mod(logger, s, negativeMod);
  assert(result->isaNumber() && result->isaNumber()->value() == 1);
  result = Calc::calc_clamp(logger, s, symbolic);
  assert(result->isaCalculation() && result->toString() == "clamp(unknown, 1)");
}

static void test_colors()
{
  SourceSpan s = span(); Logger logger;
  ColorObj color = Color::rgb(s, 10.0, tl::nullopt, 30.0, 0.5);
  assert(!color->isChannelMissing(logger, "red"));
  assert(color->isChannelMissing(logger, "green"));
  assert(!color->isChannelMissing(logger, "blue"));
  assert(!color->isChannelMissing(logger, "alpha"));
  throws_with([&] { color->isChannelMissing(logger, "bogus"); }, "doesn't have a channel");
  assert(color->getChannel(-1) == 0.5);
  assert(color->getChannelOrNull(-1).value() == 0.5);
  assert(color->getChannel(99) == 0 && color->getChannelOrNull(99).value() == 0);
  assert(color->isChannelMissing(99));
  assert(!color->isChannel0Powerless());
  throws_with([&] { color->channel("bogus"); }, "Has not channel");
  ColorObj other = Color::rgb(s, 20.0, 30.0, 40.0, 1.0);
  throws_with([&] { color->interpolate(logger, s, other, InterpolationMethod(ColorSpaces::rgb), 2); }, "Weight out of Range");
}

int main()
{
  TEST_BEGIN();
  TEST_RUN(test_units());
  TEST_RUN(test_values());
  TEST_RUN(test_callables());
  TEST_RUN(test_calculations());
  TEST_RUN(test_colors());
  return TEST_END();
}
