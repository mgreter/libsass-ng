#include "../src/ast_selectors.hpp"
#include "../src/ast_expressions.hpp"
#include "../src/ast_values.hpp"
#include "../src/ast_css.hpp"
#include "../src/ast_supports.hpp"
#include "../src/exceptions.hpp"
#include "../src/logger.hpp"

#include <cstdlib>
#include <iostream>

namespace {
using namespace Sass;

void require(bool condition, const char* message)
{
  TEST_REQUIRE(condition, message);
}

InterpolationObj text(const SourceSpan& span, const char* value)
{
  return InterpolationObj(new Interpolation(span, new ItplString(span, sass::string(value))));
}

ExpressionObj number(const SourceSpan& span, double value)
{
  return ExpressionObj(new NumberExpression(span, new Number(span, value)));
}

void selectorOperations()
{
  const SourceSpan span;
  ClassSelectorObj cls(new ClassSelector(span, ".item"));
  PlaceholderSelectorObj placeholder(new PlaceholderSelector(span, "%hidden"));
  CssParentSelectorObj parent(new CssParentSelector(span));
  CssParentSelectorObj parentCopy(new CssParentSelector(parent.ptr()));
  require(*parent == *parentCopy && !(*parent < *parentCopy), "parent copy and ordering");
  SimpleSelectors one{SimpleSelectorObj(cls.ptr())};
  SimpleSelectors unified = parent->unify(one);
  require(unified.size() == 1 && unified[0] == cls, "parent unification preserves operands");

  CompoundSelectorObj compound(new CompoundSelector(span, SimpleSelectors{SimpleSelectorObj(cls.ptr()), SimpleSelectorObj(placeholder.ptr())}));
  require(compound->hasPlaceholder() && !compound->hasInvisible(), "compound placeholder");
  require(compound->specificity() == cls->specificity() + placeholder->specificity(), "compound specificity");
  CompoundSelectorObj plain(new CompoundSelector(span, SimpleSelectors{SimpleSelectorObj(cls.ptr())}));
  require(!plain->hasPlaceholder(), "plain compound has no placeholder");
  ComplexSelectorObj complex(compound->wrapInComplex3());
  require(complex->hasPlaceholder() && !complex->hasInvisible(), "complex visibility and placeholder");
  require(complex->specificity() == compound->specificity(), "complex specificity");
  SelectorListObj list(new SelectorList(span, ComplexSelectors{complex, ComplexSelectorObj(plain->wrapInComplex3())}));
  require(list->hasPlaceholder(), "list sees placeholder");
  require(list->minSpecificity() == plain->specificity(), "list minimum specificity");
  require(list->minSpecificity() == plain->specificity(), "cached list minimum specificity");
  SelectorListObj emptyList(new SelectorList(span));
  require(emptyList->minSpecificity() == 0 && !emptyList->hasPlaceholder(), "empty list");
  ComplexSelectorObj emptyComplex(new ComplexSelector(span));
  require(emptyComplex->hasInvisible() && !emptyComplex->hasPlaceholder(), "empty complex visibility");
  require(emptyComplex->getLeadingCombinator() == nullptr, "empty complex leading combinator");

  SelectorCombinatorObj child(new SelectorCombinator(span, CHILD));
  SelectorCombinatorObj sibling(new SelectorCombinator(span, SIBLING));
  SelectorCombinatorObj copied(new SelectorCombinator(child.ptr()));
  require(*child == *copied && !(*child < *copied), "combinator copy");
  require((*child < *sibling) != (*sibling < *child), "combinator ordering");
  CplxSelComponentObj component(plain->wrapInComponent(SelectorCombinatorVector{child}));
  require(component->inspect() == ".item >" && component->inspecter() == ".item >", "component rendering");
  require(component->AstNode::toString() == ".item >", "component base rendering");
  component->appendCombinators(component->combinators());
  require(component->combinators().size() == 2 && component->combinators()[1] == child, "self append combinators");
  ComplexSelectorObj w1(component->wrapInComplex({}));
  ComplexSelectorObj w2(component->wrapInComplex(span, {}));
  ComplexSelectorObj w3(component->wrapInComplex2());
  require(w1->size() == 1 && *w1 == *w2 && *w2 == *w3, "component wrapping variants");
  ComplexSelectorObj prefixed(new ComplexSelector(span, SelectorCombinatorVector{child}, CplxSelComponentVector{plain->wrapInComponent({})}));
  ComplexSelectorObj joined(complex->concatenate(prefixed, span, false));
  require(joined->size() == 2 && joined->at(0)->combinators().size() == 1, "concatenate attaches leading combinator");
  ComplexSelectorObj joinedEmpty(emptyComplex->concatenate(prefixed, span, false));
  require(joinedEmpty->size() == 1 && joinedEmpty->leadingCombinators().size() == 1, "concatenate empty left side");
  ComplexSelectorObj onlyCombinator(emptyComplex->withAdditionalCombinators(SelectorCombinatorVector{child}));
  require(onlyCombinator->size() == 0 && onlyCombinator->leadingCombinators().size() == 1, "add combinator to empty complex");
  require(!plain->isBogusLenient(), "simple compound is not bogus");
  require(cls->isSuperselector(cls.ptr()), "selector is a superselector of itself");
  ClassSelectorObj other(new ClassSelector(span, ".other"));
  require(!cls->isSuperselector(other.ptr()), "different classes are not superselectors");
  TypeSelectorObj universal(new TypeSelector(span, "*", ""));
  require(universal->isSuperselector(cls.ptr()), "universal matches class");

  SelectorListObj plainList(plain->wrapInComplex3()->wrapInList());
  CompoundSelectorObj narrower(new CompoundSelector(span, SimpleSelectors{SimpleSelectorObj(cls.ptr()), SimpleSelectorObj(other.ptr())}));
  SelectorListObj narrowList(narrower->wrapInComplex3()->wrapInList());
  PseudoSelectorObj isClass(new PseudoSelector(span, "is"));
  isClass->selector(plainList);
  require(cls->isSuperselector(isClass.ptr()), "class is a superselector of is(the same class)");
  PseudoSelectorObj slotted(new PseudoSelector(span, "slotted", true));
  PseudoSelectorObj narrowSlotted(new PseudoSelector(span, "slotted", true));
  PseudoSelectorObj noArgument(new PseudoSelector(span, "slotted", true));
  slotted->selector(plainList); narrowSlotted->selector(narrowList);
  require(slotted->isSuperSelector(narrowSlotted.ptr()), "slotted superselector follows its argument");
  require(!slotted->isSuperSelector(noArgument.ptr()), "slotted without selector argument is not a subselector");

  PseudoSelectorObj pseudo(new PseudoSelector(span, "is"));
  pseudo->selector(emptyList);
  require(pseudo->hasInvisible(), "empty pseudo selector list is invisible");
  PseudoSelectorObj notPseudo(new PseudoSelector(span, "not"));
  notPseudo->selector(emptyList);
  require(!notPseudo->hasInvisible(), "empty not selector is not treated as invisible");
  require(!pseudo->empty(), "named pseudo is nonempty");

  AttributeSelectorObj attr(new AttributeSelector(span, QualifiedName{"data", "", false}, "=", "yes", true, 'i'));
  AttributeSelectorObj attrCopy(new AttributeSelector(attr.ptr()));
  require(*attr == *attrCopy && attr->hash() == attrCopy->hash(), "attribute copy equality and hash");
  require(attrCopy->op() == "=" && attrCopy->value() == "yes" && attrCopy->modifier() == 'i' && attrCopy->isIdentifier(), "attribute copy fields");
  require(universal->unifyUniversal({}).size() == 1, "universal unifies with empty compound");
  PseudoSelectorObj host(new PseudoSelector(span, "host"));
  require(host->unify(one).empty(), "host cannot unify with ordinary class");
  PseudoSelectorObj hover(new PseudoSelector(span, "hover"));
  require(host->unify(SimpleSelectors{SimpleSelectorObj(hover.ptr())}).empty(), "host rejects pseudo without selector argument");

  ComplexSelectorObj secondPrefixed(new ComplexSelector(span, SelectorCombinatorVector{sibling}, CplxSelComponentVector{plain->wrapInComponent({})}));
  require(!(*prefixed == *secondPrefixed), "different leading combinators are unequal");
  require((*prefixed < *secondPrefixed) != (*secondPrefixed < *prefixed), "leading combinators define ordering");
  CplxSelComponentObj childPart(plain->wrapInComponent(SelectorCombinatorVector{child}));
  CplxSelComponentObj siblingPart(plain->wrapInComponent(SelectorCombinatorVector{sibling}));
  require(!(*childPart == *siblingPart), "different component combinators are unequal");
  require((*childPart < *siblingPart) != (*siblingPart < *childPart), "component combinators define ordering");
  BoxObj box(list->sealed());
  require(box->_inner->value == list && *box == *box && !(*box < *box), "sealed selector box retains list and identity");
  require(box->hash() == box->hash(), "selector box hash is stable");
  require(box->_inner->toString().find(list->toString()) != sass::string::npos, "box renders its list");
  ModifiableBoxObj vacant(new ModifiableBox());
  require(vacant->toString().find("null") != sass::string::npos, "empty box rendering");
}

void interpolationAndExpressions()
{
  const SourceSpan span;
  sass::vector<InterpolantObj> parts;
  parts.emplace_back(new ItplString(span, sass::string("prefix")));
  parts.emplace_back(new String(span, "-middle"));
  parts.emplace_back(new Number(span, 7));
  InterpolationObj interpolation(new Interpolation(span, std::move(parts)));
  require(interpolation->getInitialPlain() == "prefix", "initial plain interpolation");
  require(interpolation->getPlainString().empty(), "multiple interpolants are not plain");
  require(interpolation->toString() == "prefix-middle7", "mixed interpolation rendering");
  require(interpolation->AstNode::toString() == "prefix-middle7", "base interpolation rendering");
  require(interpolation->first()->AstNode::toString() == "itpl: prefix", "base literal rendering");

  StringExpressionObj quoted(new StringExpression(span, text(span, "a\nb #{x}\\\""), true));
  require(quoted->getAsInterpolation(true, '"')->toString() == "\"a\\a b \\#{x}\\\\\\\"\"", "quoted interpolation escapes");
  StringExpressionObj doubleQuote(new StringExpression(SourceSpan(), sass::string("a\"b"), true));
  StringExpressionObj singleQuote(new StringExpression(SourceSpan(), sass::string("a'b"), true));
  require(doubleQuote->toString() == "'a\"b'" && singleQuote->toString() == "\"a'b\"", "quote selection for string values");

  ExpressionObj n1(number(span, 1)), n2(number(span, 2));
  ValueExpressionObj value(new ValueExpression(span, ValueObj(new Number(span, 42))));
  require(value->toString() == "42", "value expression rendering");
  MapExpressionObj map(new MapExpression(SourceSpan()));
  map->append(n1.ptr()); map->append(n2.ptr());
  map->append(n2.ptr()); map->append(n1.ptr());
  require(map->toString() == "(1: 2, 2: 1)", "map expression rendering");
  UnaryOpExpressionObj plus(new UnaryOpExpression(span, PLUS, n1));
  UnaryOpExpressionObj slash(new UnaryOpExpression(span, SLASH, n2));
  require(plus->toString() == "+1" && slash->toString() == "/2", "unary expression rendering");
  ListExpressionObj list(new ListExpression(SourceSpan(), SASS_SPACE));
  require(!list->isCalcSafe(), "empty calculation list is unsafe");
  list->append(n1.ptr()); list->append(n2.ptr());
  require(list->isCalcSafe(), "space-separated numeric list is safe");
  list->append(value.ptr());
  require(!list->isCalcSafe(), "unsafe child makes list unsafe");
  ListExpressionObj comma(new ListExpression(SourceSpan(), SASS_COMMA));
  comma->append(n1.ptr()); comma->append(n2.ptr());
  require(!comma->isCalcSafe(), "comma list is unsafe");
  ParenthesizedExpressionObj paren(new ParenthesizedExpression(span, n1.ptr()));
  require(paren->isCalcSafe(), "parenthesized numeric expression is safe");
  SelectorExpressionObj selector(new SelectorExpression(SourceSpan()));
  require(!selector->isCalcSafe() && selector->toString() == "&", "selector expression is unsafe");

  IfConditionObj raw(new IfCondition(span, IfCondition::RAW));
  raw->name(text(span, "enabled"));
  IfConditionObj raw2(new IfCondition(span, IfCondition::RAW));
  raw2->name(text(span, "other"));
  IfConditionObj negation(new IfCondition(span, IfCondition::NEGATION));
  negation->conditions().push_back(raw);
  IfConditionObj parens(new IfCondition(span, IfCondition::PARENTHESIZED));
  parens->conditions().push_back(negation);
  IfConditionObj op(new IfCondition(span, IfCondition::OPERATION));
  op->isOr(true); op->conditions().push_back(parens); op->conditions().push_back(raw2);
  require(op->toString() == "(not enabled) or other", "if condition operators");
  IfConditionObj fn(new IfCondition(span, IfCondition::FUNCTION));
  fn->name(text(span, "supports")); fn->arguments(text(span, "display: grid"));
  require(fn->toString() == "supports(display: grid)", "if condition function");
  IfConditionObj sass(new IfCondition(span, IfCondition::SASS));
  sass->expression(n1);
  require(sass->toString() == "sass(1)", "if condition sass expression");
  CssIfExpressionObj cssIf(new CssIfExpression(span));
  cssIf->branches().push_back(IfBranch(op, n1));
  cssIf->branches().push_back(IfBranch(IfConditionObj(), n2));
  require(cssIf->toString() == "if((not enabled) or other: 1; else: 2)", "CSS if expression");

  SupportsConditionObj supports(new SupportsFunction(span, text(span, "selector"), text(span, ".item")));
  SupportsExpressionObj supportsExpr(new SupportsExpression(span, supports.ptr()));
  require(supportsExpr->toString() == "(NO INSPECT FOR SUPPORTS EXPRESSION)", "supports debug rendering");
  CallableArgumentsObj args(new CallableArguments(span, ExpressionVector{n1}, nullptr, n2.ptr(), n1.ptr()));
  const EnvKey key(sass::string("named_arg"));
  args->addNamed(key, n2.ptr());
  IfExpressionObj oldIf(new IfExpression(span, args.ptr()));
  require(oldIf->toString() == "if(1, named-arg: 2, 2..., 1...)", "if invocation renders all argument kinds");
  require(n1->AstNode::toString() == "1", "base expression rendering");

  CssMediaQueryVectorObj queries(new CssMediaQueryVector());
  queries->push_back(CssMediaQueryObj(new CssMediaQuery(span, StringVector{"(width: 1px)", "(color)"})));
  CssMediaRuleObj media(new CssMediaRule(span, nullptr, queries.ptr()));
  require(media->AstNode::toString() == "(width: 1px), (color), ", "base media rule rendering");
  CssMediaRuleObj noMedia(new CssMediaRule(span, nullptr, nullptr));
  require(noMedia->AstNode::toString().empty(), "base media rule rendering without queries");
  ClassSelectorObj cls(new ClassSelector(span, ".example"));
  SelectorListObj selectorList(cls->wrapInComplex({})->wrapInList());
  BoxObj box(selectorList->sealed());
  CssStyleRuleObj style(new CssStyleRule(span, nullptr, box.ptr()));
  require(style->AstNode::toString() == selectorList->toString(), "base style rule rendering");
  CssStyleRuleObj noStyle(new CssStyleRule(span, nullptr, nullptr));
  require(!noStyle->AstNode::toString().empty(), "base style without selector has type name");

  ImportBaseObj import(new ImportBase(span));
  ImportBaseObj importCopy(new ImportBase(import.ptr()));
  require(!importCopy->AstNode::toString().empty(), "copied import has a debug type name");
  Logger logger;
  ItplStringObj literal(new ItplString(span, sass::string("plain")));
  bool rejected = false;
  try { literal->simplify(logger); }
  catch (const Exception::SassScriptException& error) {
    rejected = sass::string(error.what()).find("Unexpected calculation argument") != sass::string::npos;
  }
  require(rejected, "non-calculation AST node is rejected with a diagnostic");
  BooleanObj boolean(new Boolean(span, true));
  BooleanObj boolean2(new Boolean(span, false));
  rejected = false;
  try { boolean->remainder(boolean2.ptr(), logger, span); }
  catch (const Exception::UndefinedOperation& error) {
    rejected = sass::string(error.what()).find("%%") != sass::string::npos;
  }
  require(rejected, "unsupported remainder reports its operator");
}

void iterators()
{
  const SourceSpan span;
  Iterator nullIterator(nullptr, false);
  require(nullIterator.isLast() && *nullIterator == nullptr, "null iterator");
  ++nullIterator; nullIterator += 3; nullIterator -= 3;
  require(*nullIterator == nullptr, "null iterator remains null");
  ValueObj a(new Number(span, 1)), b(new Number(span, 2));
  Iterator single(a.ptr(), false);
  require(single.isLast() && *single == a.ptr(), "singleton iterator");
  single += 3;
  require(single == Iterator(a.ptr(), true), "singleton iterator clamps to end");
  ListObj list(new List(span, ValueVector{a, b}, SASS_COMMA));
  Iterator li(list.ptr(), false);
  require(!li.isLast(), "list first is not last");
  li += 1;
  require(li.isLast() && *li == b.ptr(), "list last element");
  li += 50;
  require(li == Iterator(list.ptr(), true), "list iterator clamps to end");
  MapObj map(new Map(span));
  map->insertOrSet(a, b);
  Iterator mi(map.ptr(), false);
  require(mi.isLast() && (*mi)->isaList(), "map iterator yields pair list");
  mi += 5;
  require(mi == Iterator(map.ptr(), true), "map iterator clamps to end");
}
}

int main()
{
  TEST_BEGIN();
  TEST_RUN(selectorOperations());
  TEST_RUN(interpolationAndExpressions());
  TEST_RUN(iterators());
  return TEST_END();
}
