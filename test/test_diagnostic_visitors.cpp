#include "content_helpers.h"
#include "capi_sass.hpp"

#include "ast_callable.hpp"
#include "ast_colors.hpp"
#include "ast_css.hpp"
#include "ast_expressions.hpp"
#include "ast_nodes.hpp"
#include "ast_supports.hpp"
#include "ast_values.hpp"
#include "compiler.hpp"
#include "css_clone.hpp"
#include "css_every.hpp"
#include "environment.hpp"
#include "exceptions.hpp"
#include "inspect.hpp"
#include "logger.hpp"
#include "replace_expressions.hpp"
#include "output.hpp"
#include "sources.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <string>
#include <type_traits>
#include <utility>

namespace {

  // The actual wrapper chain is Output -> Cssize -> Inspect -> Emitter.
  // Its non-const lvalue parameters reject direct temporary options. A
  // forwarder or conversion can hide a temporary: the owner must outlive
  // every emitter, including one created inside a wrapper or by moving it.
  static_assert(std::is_constructible<Sass::Emitter, const Sass::OutputOptions&>::value,
    "Emitter accepts long-lived const options");
  static_assert(!std::is_constructible<Sass::Emitter, Sass::OutputOptions&&>::value,
    "Emitter rejects temporary options");
  static_assert(!std::is_constructible<Sass::Emitter, const Sass::OutputOptions&&>::value,
    "Emitter rejects const temporary options");
  static_assert(!std::is_constructible<Sass::Emitter, Sass::Logger&&>::value,
    "Emitter rejects temporary derived options");
  static_assert(std::is_constructible<Sass::Inspect, const Sass::OutputOptions&>::value,
    "Inspect accepts long-lived const options");
  static_assert(!std::is_constructible<Sass::Inspect, Sass::OutputOptions&&>::value,
    "Inspect rejects temporary options");
  static_assert(!std::is_constructible<Sass::Inspect, const Sass::OutputOptions&&>::value,
    "Inspect rejects const temporary options");
  static_assert(!std::is_constructible<Sass::Inspect, Sass::Logger&&>::value,
    "Inspect rejects temporary derived options");
  static_assert(std::is_constructible<Sass::Cssize, Sass::OutputOptions&>::value,
    "Cssize accepts mutable lvalue options");
  static_assert(!std::is_constructible<Sass::Cssize, const Sass::OutputOptions&>::value,
    "Cssize requires mutable options");
  static_assert(!std::is_constructible<Sass::Cssize, Sass::OutputOptions&&>::value,
    "Cssize rejects temporary options");
  static_assert(!std::is_constructible<Sass::Cssize, const Sass::OutputOptions&&>::value,
    "Cssize rejects const temporary options");
  static_assert(std::is_constructible<Sass::Output, Sass::OutputOptions&>::value,
    "Output accepts mutable lvalue options");
  static_assert(!std::is_constructible<Sass::Output, const Sass::OutputOptions&>::value,
    "Output requires mutable options");
  static_assert(!std::is_constructible<Sass::Output, Sass::OutputOptions&&>::value,
    "Output rejects temporary options");
  static_assert(!std::is_constructible<Sass::Output, const Sass::OutputOptions&&>::value,
    "Output rejects const temporary options");
  static_assert(!std::is_constructible<Sass::Output, Sass::Logger&&>::value,
    "Output rejects temporary derived options");

  template <typename ExceptionType>
  void expectMessage(const ExceptionType& exception, const char* expected)
  {
    try {
      throw exception;
    }
    catch (const ExceptionType& caught) {
      if (std::string(caught.what()) != expected) {
        std::cerr << "diagnostic mismatch: expected <" << expected << "> got <" << caught.what() << ">\n";
      }
      assert(std::string(caught.what()) == expected);
    }
  }

  std::string compileStyleSheet(const std::string& source)
  {
    SassCompiler* compiler = sass_make_compiler();
    assert(compiler);
    sass_compiler_set_logger_colors(compiler, false);
    sass_compiler_set_logger_unicode(compiler, false);
    sass_compiler_set_suppress_stderr(compiler, true);

    SassImport* input = test_content_import(source.c_str(), "diagnostic-visitors.scss");
    assert(input);
    sass_compiler_set_entry_point(compiler, input);
    sass_delete_import(input);
    sass_compiler_parse(compiler);
    sass_compiler_compile(compiler);
    sass_compiler_render(compiler);

    if (sass_compiler_get_status(compiler) != 0) {
      const SassError* error = sass_compiler_get_error(compiler);
      std::cerr << "compile failure: " << (error ? sass_error_get_formatted(error) : "unknown") << "\n";
    }
    assert(sass_compiler_get_status(compiler) == 0);
    const char* output = sass_compiler_get_output_string(compiler);
    assert(output);
    std::string css(output);
    sass_delete_compiler(compiler);
    return css;
  }

  class TestEveryCssVisitor : public Sass::EveryCssVisitor
  {
  public:
    size_t declarations = 0;
    ~TestEveryCssVisitor() {}
    bool visitCssDeclaration(Sass::CssDeclaration*) override
    {
      ++declarations;
      return true;
    }
  };

  class StopAtFirstDeclaration : public Sass::EveryCssVisitor
  {
  public:
    size_t declarations = 0;
    ~StopAtFirstDeclaration() {}
    bool visitCssDeclaration(Sass::CssDeclaration*) override
    {
      ++declarations;
      return false;
    }
  };

  class TestParentStatement : public Sass::ParentStatement
  {
  public:
    TestParentStatement(const Sass::SourceSpan& span, Sass::StatementVector&& children)
      : ParentStatement(span, std::move(children)) {}
    Sass::Value* accept(Sass::StatementVisitor<Sass::Value*>*) override { return nullptr; }
    void accept(Sass::StatementVisitor<void>*) override {}
  };

  class TestCallableDeclaration : public Sass::CallableDeclaration
  {
  public:
    TestCallableDeclaration(const Sass::SourceSpan& span, const Sass::EnvKey& name)
      : CallableDeclaration(span, name, nullptr, Sass::StatementVector()) {}
    Sass::Value* accept(Sass::StatementVisitor<Sass::Value*>*) override { return nullptr; }
    void accept(Sass::StatementVisitor<void>*) override {}
  };

  Sass::CssStyleRule* makeStyleRule(const Sass::SourceSpan& span,
    Sass::CssParentNode* parent, const sass::string& className,
    const sass::string& property, Sass::Value* value)
  {
    using namespace Sass;
    SimpleSelectors simples;
    simples.emplace_back(SASS_MEMORY_NEW(ClassSelector, span, className));
    CompoundSelector* compound = SASS_MEMORY_NEW(CompoundSelector, span, std::move(simples));
    SelectorCombinatorVector combinators;
    CplxSelComponentVector components;
    components.emplace_back(SASS_MEMORY_NEW(CplxSelComponent, span,
      std::move(combinators), compound));
    ComplexSelectors complexes;
    complexes.emplace_back(SASS_MEMORY_NEW(ComplexSelector, span, std::move(components)));
    SelectorList* selector = SASS_MEMORY_NEW(SelectorList, span, std::move(complexes));
    CssStyleRule* style = SASS_MEMORY_NEW(CssStyleRule, span, parent, selector->sealed());
    style->append(SASS_MEMORY_NEW(CssDeclaration, span, property, value));
    return style;
  }

  void testCssVisitorsAndOutput()
  {
    using namespace Sass;

    const SourceSpan span = SourceSpan::internal32("diagnostic-visitors.scss");
    CssRootObj root(SASS_MEMORY_NEW(CssRoot, span));
    root->append(SASS_MEMORY_NEW(CssComment, span,
      sass::string("/* title\n    continued */"), true, true));

    CssImport* imported = SASS_MEMORY_NEW(CssImport, span,
      sass::string("\"reset.css\""), sass::string());
    imported->outOfOrder(true);
    root->append(imported);

    CssAtRule* layer = SASS_MEMORY_NEW(CssAtRule, span, root,
      sass::string("layer"), sass::string("components"), false);
    root->addChildAt(layer);
    layer->append(SASS_MEMORY_NEW(CssComment, span,
      sass::string("/* layer comment */"), true, false));
    CssStyleRule* layeredStyle = makeStyleRule(span, layer, ".layered", "display",
      SASS_MEMORY_NEW(String, span, "grid"));
    layer->addChildAt(layeredStyle);

    CssStyleRule* style = makeStyleRule(span, root, ".panel", "color",
      Color::rgb(span, 12, 34, 56, 1));
    root->addChildAt(style);

    StringVector features;
    features.emplace_back("(min-width: 20px)");
    CssMediaQueryVector* queryVector = SASS_MEMORY_NEW(CssMediaQueryVector);
    queryVector->emplace_back(SASS_MEMORY_NEW(CssMediaQuery,
      span, sass::string("screen"), sass::string(), std::move(features)));
    CssMediaRule* media = SASS_MEMORY_NEW(CssMediaRule, span, root, queryVector);
    root->addChildAt(media);
    media->addChildAt(makeStyleRule(span, media, ".small", "margin",
      SASS_MEMORY_NEW(Number, span, 2, "px")));

    CssSupportsRule* supports = SASS_MEMORY_NEW(CssSupportsRule, span, root,
      ValueObj(SASS_MEMORY_NEW(String, span, "display: grid")));
    root->addChildAt(supports);
    CssStyleRule* supportedStyle = makeStyleRule(span, supports, ".supported", "display",
      SASS_MEMORY_NEW(String, span, "grid"));
    supports->addChildAt(supportedStyle);

    CssAtRule* keyframes = SASS_MEMORY_NEW(CssAtRule, span, root,
      sass::string("keyframes"), sass::string("pulse"), false);
    root->addChildAt(keyframes);
    StringVector frameSelector;
    frameSelector.emplace_back("from");
    CssKeyframeBlock* frame = SASS_MEMORY_NEW(CssKeyframeBlock,
      span, keyframes, std::move(frameSelector));
    keyframes->addChildAt(frame);
    frame->append(SASS_MEMORY_NEW(CssDeclaration, span, "opacity",
      SASS_MEMORY_NEW(Number, span, 0)));

    TestEveryCssVisitor every;
    assert(root->accept(&every));
    assert(every.declarations == 5);
    StopAtFirstDeclaration stop;
    assert(!root->accept(&stop));
    assert(stop.declarations == 1);

    CssRootObj emptyRoot(SASS_MEMORY_NEW(CssRoot, span));
    CssAtRuleObj copiedLayer(SASS_MEMORY_COPY(layer));
    CssKeyframeBlockObj copiedFrame(SASS_MEMORY_COPY(frame));
    CssSupportsRuleObj copiedSupports(SASS_MEMORY_COPY(supports));
    assert(root->equalsIgnoringChildren(emptyRoot));
    assert(layer->equalsIgnoringChildren(copiedLayer));
    assert(frame->equalsIgnoringChildren(copiedFrame));
    assert(supports->equalsIgnoringChildren(copiedSupports));
    assert(*media == *media);
    CssStyleRuleObj styleClone(style->clone(false));
    assert(styleClone != style);
    assert(style->equalsIgnoringChildren(styleClone));

    sass::map::unordered::ptr<SelectorListObj, BoxObj> selectorMap;
    selectorMap[SelectorListObj(style->selector())] = style->boxsel();
    selectorMap[SelectorListObj(layeredStyle->selector())] = layeredStyle->boxsel();
    selectorMap[SelectorListObj(supportedStyle->selector())] = supportedStyle->boxsel();
    CssStyleRule* mediaStyle = media->elements()[0]->isaCssStyleRule();
    assert(mediaStyle);
    selectorMap[SelectorListObj(mediaStyle->selector())] = mediaStyle->boxsel();
    CssClone clone(selectorMap);
    CssRootObj copied(root->accept(&clone)->isaCssRoot());
    assert(copied && copied != root);
    assert(copied->size() == root->size());
    assert(copied->elements()[0] != root->elements()[0]);

    OutputOptions options(SASS_STYLE_EXPANDED, 10);
    Output output(options);
    root->accept(&output);
    OutputBuffer rendered = output.getBuffer();
    assert(rendered.buffer.find("@import") != sass::string::npos);
    assert(rendered.buffer.find("@layer components") != sass::string::npos);
    assert(rendered.buffer.find(".panel") != sass::string::npos);
    assert(rendered.buffer.find("@media screen") != sass::string::npos);
    assert(rendered.buffer.find("@supports") != sass::string::npos);
    assert(rendered.buffer.find("@keyframes pulse") != sass::string::npos);
    assert(rendered.buffer.find("continued") != sass::string::npos);

    OutputOptions compactOptions(SASS_STYLE_COMPACT, 10);
    Emitter compact(compactOptions);
    compact.append_mandatory_space();
    compact.append_delimiter();
    compact.indentation = 2;
    compact.append_special_linefeed();
    compact.append_optional_linefeed();
    compact.append_string("comment\n  continuation");
    sass::string_view alias(compact.buffer().data(), compact.buffer().size());
    compact.indent_comment(alias, 2);
    sass::string_view tokenAlias(compact.buffer().data(), compact.buffer().size());
    compact.append_token(tokenAlias, root);
    const sass::string emitterText = compact.get_buffer(true);
    assert(!emitterText.empty());

    OutputOptions mappedOptions(SASS_STYLE_EXPANDED, 10);
    mappedOptions.mapopt.mode = SASS_SRCMAP_CREATE;
    Emitter mapped(mappedOptions);
    mapped.add_source_index(0);
    mapped.schedule_mapping(style);
    mapped.add_open_mapping(style, true);
    mapped.append_token("mapped", style);
    mapped.add_close_mapping(style, true);
    assert(mapped.get_buffer().find("mapped") != sass::string::npos);
  }

  void testCalculationInspectionAndStatementConstructors()
  {
    using namespace Sass;

    const SourceSpan span = SourceSpan::internal32("diagnostic-visitors.scss");
    OutputOptions options(SASS_STYLE_EXPANDED, 10);
    Inspect inspect(options);
    inspect.inspect = true;
    Number large(span, 1e22);
    large.accept(&inspect);
    assert(inspect.buffer() == "10000000000000000000000");

    sass::vector<AstNodeObj> args;
    args.emplace_back(SASS_MEMORY_NEW(Number, span, 1, "px"));
    args.emplace_back(SASS_MEMORY_NEW(Number, span, 2, "px"));
    CalculationObj calculation(SASS_MEMORY_NEW(Calculation, span, "min", std::move(args)));
    Inspect calculationOutput(options);
    calculation->accept(&calculationOutput);
    assert(calculationOutput.buffer() == "min(1px, 2px)");

    AstNodeObj nested(SASS_MEMORY_NEW(CalcOperation, span, ADD,
      SASS_MEMORY_NEW(Number, span, 1), SASS_MEMORY_NEW(Number, span, 2)));
    ValueObj product(SASS_MEMORY_NEW(CalcOperation, span, MUL,
      nested.ptr(), SASS_MEMORY_NEW(Number, span, 3)));
    Inspect nestedOutput(options);
    nestedOutput._writeCalculationValue(product.ptr());
    assert(nestedOutput.buffer() == "(1 + 2) * 3");

    Units complexUnits;
    complexUnits.numerators.emplace_back("px");
    complexUnits.denominators.emplace_back("s");
    Number complexNumber(span, 4, complexUnits);
    Inspect unitsOutput(options);
    unitsOutput._writeCalculationValue(&complexNumber);
    assert(unitsOutput.buffer().find("4px") == 0);
    assert(unitsOutput.buffer().find("1s") != sass::string::npos);

    Inspect specialOutput(options);
    Number notANumber(span, (std::numeric_limits<double>::quiet_NaN)(), "px");
    specialOutput._writeCalculationValue(&notANumber);
    assert(specialOutput.buffer().find("NaN") == 0);

    Inspect fallbackOutput(options);
    InterpolationObj unsupported(SASS_MEMORY_NEW(Interpolation, span));
    fallbackOutput._writeCalculationValue(unsupported.ptr());
    assert(fallbackOutput.buffer() == "[NOSUP]");

    Inspect hwbOutput(options);
    hwbOutput.inspect = true;
    ColorObj hwb(Color::hwb(span, 180, 0.2, 0.3, 1));
    hwb->accept(&hwbOutput);
    assert(hwbOutput.buffer().find("hwb(") == 0);

    sass::vector<InterpolantObj> interpolationItems;
    interpolationItems.emplace_back(SASS_MEMORY_NEW(ItplString, span, sass::string("prefix-")));
    interpolationItems.emplace_back(SASS_MEMORY_NEW(Number, span, 8));
    InterpolationObj interpolation(SASS_MEMORY_NEW(Interpolation, span,
      std::move(interpolationItems)));
    Inspect interpolationOutput(options);
    interpolationOutput.acceptInterpolation(interpolation.ptr());
    assert(interpolationOutput.buffer().find("prefix-") == 0);

    StatementVector children;
    children.emplace_back(SASS_MEMORY_NEW(WarnRule, SourceSpan(span),
      SASS_MEMORY_NEW(StringExpression, SourceSpan(span),
        InterpolationObj(SASS_MEMORY_NEW(Interpolation, span,
          SASS_MEMORY_NEW(ItplString, span, sass::string("warning")))))));
    TestParentStatement parent(span, std::move(children));
    assert(!parent.hasContent());
    TestCallableDeclaration underscoreName(span, EnvKey("named_rule"));
    TestCallableDeclaration hyphenName(span, EnvKey("named-rule"));
    assert(underscoreName == hyphenName);
  }
  void testExceptionFormatting()
  {
    using namespace Sass;
    using namespace Sass::Exception;

    const SourceSpan span = SourceSpan::internal32("diagnostic-visitors");
    const Number number(span, 7, "px");
    expectMessage(RuntimeException("runtime failure", {}, span), "runtime failure");
    expectMessage(UnitMissing({}, number, "em", "amount"), "$amount: Expected 7px to have unit \"em\".");
    UnitMissing unnamed({}, number, "em");
    expectMessage(unnamed, "Expected 7px to have unit \"em\".");
    assert(unnamed.traces.size() == 1 && unnamed.traces[0].pstate == span);
    expectMessage(CustomImportNotFound({}, "missing.scss"),
      "Can't find stylesheet \"missing.scss\".\nAs requested by custom importer.");
    expectMessage(CustomImportAmbigous({}, "ambiguous.scss"),
      "CustomImportAmbigous \"ambiguous.scss\".\nAs requested by custom importer.");
    expectMessage(CustomImportLoadError({}, "broken.scss"),
      "CustomImportLoadError \"broken.scss\".\nAs requested by custom importer.");
    expectMessage(EndlessExtendError({}), "Extend is creating an absurdly big selector, aborting!");
    expectMessage(TooFewArguments({}, size_t(1), size_t(2)),
      "2 arguments required, but only 1 was passed.");
    expectMessage(TooManyArguments({}, size_t(3), size_t(1), true),
      "Only 1 positional argument allowed, but 3 were passed.");
    expectMessage(MissingArgument({}, EnvKey("color_name")), "Missing argument $color-name.");
    expectMessage(MissingArgument({}, sass::string("plain-name")), "Missing argument $plain-name.");
    expectMessage(ArgumentGivenTwice({}, EnvKey("shade")),
      "Argument $shade was passed both by position and by name.");
    expectMessage(MustHaveArguments({}, "rgb"), "rgb() must have at least one argument.");
    expectMessage(NoAngleArgument({}, &number, "angle"),
      "$angle: Expected 7px to have an angle unit (deg, grad, rad, turn).");
    expectMessage(MixedParamGroups({}, "RGB", StringVector{ "hue", "saturation" }),
      "RGB parameters may not be passed along with hue or saturation parameters.");
    expectMessage(ModuleUnknown({}, "colors"), "There is no module with namespace \"colors\".");
    expectMessage(ModuleAlreadyKnown({}, "colors"), "There's already a module with namespace \"colors\".");
    expectMessage(TardyAtRule({}, "@use"), "@use rules must be written before any other rules.");
    expectMessage(InvalidDefaultNamespace({}, "bad-name"),
      "The default namespace \"bad-name\" is not a valid Sass identifier.\n\nRecommendation: add an \"as\" clause to define an explicit namespace.");
    expectMessage(UnknownImport({}), "Can't find stylesheet to import.");
    expectMessage(VariableUnknown({}, EnvKey("missing")), "Undefined variable.");
    expectMessage(InvalidSassIdentifier({}, "bad$name"), "Invalid Sass identifier \"bad$name\"");

    ExpressionFlatMapObj given(SASS_MEMORY_NEW0(ExpressionFlatMap));
    (*given)[EnvKey("extra_arg")] = SASS_MEMORY_NEW(NumberExpression, span,
      SASS_MEMORY_NEW(Number, span, 1));
    expectMessage(MissingMathOp({}, (*given)[EnvKey("extra_arg")].ptr()), "Missing math operator.");
    expectMessage(InvalidCssValue({}, number), "7px isn't a valid CSS value.");
    EnvKeySet expected;
    expected.insert(EnvKey("required"));
    expectMessage(TooFewArguments({}, given, expected), "No argument named $extra_arg.");

    ValueFlatMapObj names(SASS_MEMORY_NEW0(ValueFlatMap));
    (*names)[EnvKey("shade")] = SASS_MEMORY_NEW(Number, span, 1);
    expectMessage(UnknownNamedArgument({}, names.ptr()), "No argument named $shade.");
    expectMessage(DuplicateKeyArgument({}, names.ptr()),
      "Argument $shade was passed both by position and by name.");

    expectMessage(SassScriptException({}, "amount", "is invalid"), "$amount: is invalid");
    expectMessage(SassScriptException({}, span, "plain diagnostic"), "plain diagnostic");
  }

  void testEnvironmentReferences()
  {
    using namespace Sass;

    Compiler compiler;
    EnvRoot& root = compiler.varRoot;
    EnvRefs local(root, root.idxs, false, false, true);
    const EnvKey localName("sample_value");
    const EnvRef localRef = local.createVariable(localName);
    assert(localRef.isValid());
    assert(localRef.toString() == "0");
    assert(localRef.isSemiGlobal());
    assert(!localRef.isImport());
    assert(!localRef.isInternal());
    assert(!localRef.isCompiled());
    assert(local.nextScope() == root.idxs);
    assert(local.hoistsVariables());

    EnvRef invalid;
    assert(!invalid.isValid());
    assert(!invalid.isImport());
    assert(!invalid.isInternal());
    assert(!invalid.isSemiGlobal());
    assert(!invalid.isCompiled());
    assert(invalid.toString() == "4294967295");
    assert(EnvRef(0).isPrivate(0));

    const SourceSpan span;
    EnvRoot::VarSlot slot;
    {
      EnvScope scope(root, &local);
      assert(compiler.envstack.back() == &local);
      root.setVariable(localRef, SASS_MEMORY_NEW(Number, span, 42), false);
      assert(root.getVariable(localRef)->inspect() == "42");
      slot = root.getVariableSlot(localRef);
      assert(!slot.internal);
      assert(root.getSlotValue(slot) == root.getVariable(localRef).ptr());
      assert(root.findVarIdx(localName) == localRef);

      sass::vector<EnvOffsets> offsets;
      captureEnvOffsets(offsets, &local);
      assert(offsets.size() == 2);
      const size_t savedOffset = local.varOffset;
      local.varOffset += 10;
      {
        EnvClosure closure(offsets);
        assert(local.varOffset == savedOffset);
      }
      assert(local.varOffset == savedOffset + 10);
      local.varOffset = savedOffset;
    }
    assert(root.getSlotValue(slot) == nullptr);

    EnvRefs imported(root, &local, true, false, false);
    EnvRefs topLevelImport(root, root.idxs, true, false, false);
    assert(!imported.hoistsVariables());
    assert(topLevelImport.hoistsVariables());
    EnvRef importRef(&imported, 3);
    assert(importRef.isImport());
    assert(!importRef.isInternal());
    assert(!importRef.isSemiGlobal());
    imported.isCompiled = true;
    assert(EnvRef(&imported, 3).isCompiled());

    EnvRefs* internal = root.createInternalScope();
    EnvRef internalVariable = internal->createVariable(EnvKey("builtin_value"));
    internal->createFunction(EnvKey("builtin_function"));
    internal->createMixin(EnvKey("builtin_mixin"));
    assert(internalVariable.isValid());
    assert(internalVariable.idxs == nullptr);
    assert(internalVariable.isPrivate(0));
    root.setVariable(internalVariable, SASS_MEMORY_NEW(Number, span, 9), false);
    assert(root.getVariable(internalVariable)->inspect() == "9");
  }

  void testReplaceExpressionVisitor()
  {
    using namespace Sass;

    const SourceSpan span;
    ReplaceExpressionVisitor visitor;
    NumberExpression* feature = SASS_MEMORY_NEW(NumberExpression, span,
      SASS_MEMORY_NEW(Number, span, 12));
    StringExpression* value = SASS_MEMORY_NEW(StringExpression, SourceSpan(span),
      InterpolationObj(SASS_MEMORY_NEW(Interpolation, span,
        SASS_MEMORY_NEW(ItplString, span, sass::string("grid")))), false);
    SupportsDeclaration* declaration = SASS_MEMORY_NEW(SupportsDeclaration,
      span, feature, value);
    SupportsInterpolation* interpolation = SASS_MEMORY_NEW(SupportsInterpolation,
      span, SASS_MEMORY_NEW(BooleanExpression, span, SASS_MEMORY_NEW(Boolean, span, true)));
    SupportsOperation* operation = SASS_MEMORY_NEW(SupportsOperation,
      span, declaration, interpolation, SupportsOperation::AND);
    SupportsConditionObj condition(SASS_MEMORY_NEW(SupportsNegation, span, operation));

    SupportsConditionObj clonedCondition(visitor.visitSupportsCondition(condition));
    SupportsNegation* clonedNegation = clonedCondition->isaSupportsNegation();
    assert(clonedNegation && clonedNegation != condition);
    SupportsOperation* clonedOperation = clonedNegation->condition()->isaSupportsOperation();
    assert(clonedOperation && clonedOperation != operation);
    assert(clonedOperation->operand() == SupportsOperation::AND);
    SupportsDeclaration* clonedDeclaration = clonedOperation->left()->isaSupportsDeclaration();
    assert(clonedDeclaration && clonedDeclaration != declaration);
    assert(clonedDeclaration->feature()->isaNumberExpression() == feature);
    SupportsInterpolation* clonedInterpolation = clonedOperation->right()->isaSupportsInterpolation();
    assert(clonedInterpolation && clonedInterpolation != interpolation);
    assert(clonedInterpolation->value()->isaBooleanExpression() != nullptr);

    sass::vector<InterpolantObj> pieces;
    pieces.emplace_back(SASS_MEMORY_NEW(ItplString, span, sass::string("before-")));
    pieces.emplace_back(SASS_MEMORY_NEW(NumberExpression, span,
      SASS_MEMORY_NEW(Number, span, 5)));
    Interpolation* originalText = SASS_MEMORY_NEW(Interpolation, span, std::move(pieces));
    StringExpressionObj originalString(SASS_MEMORY_NEW(StringExpression,
      SourceSpan(span), InterpolationObj(originalText), false));
    StringExpressionObj clonedString(originalString->accept(&visitor)->isaStringExpression());
    assert(clonedString && clonedString != originalString);
    assert(!clonedString->hasQuotes());
    assert(clonedString->text() != originalString->text());
    assert(clonedString->text()->size() == 2);
    assert(clonedString->toString() == originalString->toString());

    StringExpressionObj quotedString(SASS_MEMORY_NEW(StringExpression,
      span, InterpolationObj(originalText), true));
    StringExpressionObj quotedClone(quotedString->accept(&visitor)->isaStringExpression());
    assert(quotedClone && quotedClone != quotedString && quotedClone->hasQuotes());
    assert(quotedClone->text() != quotedString->text());
    assert(quotedClone->text()->size() == 2);
    assert(quotedClone->text()->elements()[1] == quotedString->text()->elements()[1]);
    assert(quotedClone->toString() == quotedString->toString());

    BooleanExpressionObj trueExpr(SASS_MEMORY_NEW(BooleanExpression, span, SASS_MEMORY_NEW(Boolean, span, true)));
    BooleanExpressionObj falseExpr(SASS_MEMORY_NEW(BooleanExpression, span, SASS_MEMORY_NEW(Boolean, span, false)));
    assert(trueExpr->toString() == "true");
    assert(falseExpr->toString() == "false");

    ExpressionVector positional;
    positional.emplace_back(SASS_MEMORY_NEW(NumberExpression, span,
      SASS_MEMORY_NEW(Number, span, 3)));
    ExpressionFlatMap* named = SASS_MEMORY_NEW0(ExpressionFlatMap);
    (*named)[EnvKey("flag")] = SASS_MEMORY_NEW(BooleanExpression, span,
      SASS_MEMORY_NEW(Boolean, span, true));
    Expression* rest = SASS_MEMORY_NEW(NullExpression, span,
      SASS_MEMORY_NEW(Null, span));
    Expression* kwdRest = SASS_MEMORY_NEW(VariableExpression, SourceSpan(span), EnvKey("kwargs"));
    CallableArguments* arguments = SASS_MEMORY_NEW(CallableArguments, span,
      std::move(positional), named, rest, kwdRest);
    FunctionExpressionObj function(SASS_MEMORY_NEW(FunctionExpression,
      SourceSpan(span), "sample", arguments, "module"));
    FunctionExpressionObj clonedFunction(function->accept(&visitor)->isaFunctionExpression());
    assert(clonedFunction && clonedFunction != function);
    assert(clonedFunction->name() == function->name());
    assert(clonedFunction->ns() == function->ns());
    assert(clonedFunction->toString().find("module.sample(") == 0);
    assert(clonedFunction->arguments() != function->arguments());
    assert(clonedFunction->arguments()->positional().size() == 1);
    assert(clonedFunction->arguments()->hasNamed());
    assert(clonedFunction->arguments()->restArg() != nullptr);
    assert(clonedFunction->arguments()->kwdRest() != nullptr);
    assert(clonedFunction->arguments()->positional()[0]->isaNumberExpression() ==
      function->arguments()->positional()[0]->isaNumberExpression());

    ParenthesizedExpressionObj parens(SASS_MEMORY_NEW(ParenthesizedExpression,
      span, feature));
    ParenthesizedExpressionObj clonedParens(parens->accept(&visitor)->isaParenthesizedExpression());
    assert(clonedParens && clonedParens != parens);
    assert(clonedParens->expression() == parens->expression());
    UnaryOpExpressionObj unary(SASS_MEMORY_NEW(UnaryOpExpression,
      span, MINUS, ExpressionObj(feature)));
    UnaryOpExpressionObj clonedUnary(unary->accept(&visitor)->isaUnaryOpExpression());
    assert(clonedUnary && clonedUnary != unary);
    assert(clonedUnary->operand() == unary->operand());
  }

  void testBorrowedOptionsAndSourceBackedDiagnostics()
  {
    using namespace Sass;

    OutputOptions options(SASS_STYLE_EXPANDED, 10);
    Emitter initial(options);
    Emitter moved(std::move(initial));
    Cssize cssize(options);
    Output output(options);
    options.output_style = SASS_STYLE_COMPRESSED;
    assert(moved.output_style() == SASS_STYLE_COMPRESSED);
    assert(cssize.output_style() == SASS_STYLE_COMPRESSED);
    assert(output.output_style() == SASS_STYLE_COMPRESSED);

    // SourceSpan owns a shared source; diagnostics need a source with a valid
    // resolved path and positions in its content. A default span is not valid
    // for rendering; use internal32 for synthetic frames, not a null source.
    SourceSpan span;
    {
      SourceDataObj source = SASS_MEMORY_NEW(SourceString,
        "diagnostic-source.scss", sass::string("first line\n  color: red;\n"));
      span = SourceSpan(source, Offset::init(1, 2), Offset::init(0, 5));
    }
    Logger logger(false, false, 10, 80, SASS_STYLE_EXPANDED);
    logger.addDebug("details", span);
    assert(logger.logstrm.str().find("diagnostic-source.scss:2 DEBUG: details") != sass::string::npos);
    logger.logstrm.str(sass::string());
    logger.addWarning(span, Logger::WARN_CAPI_FN, []() { return "source warning"; });
    const sass::string warning = logger.logstrm.str();
    assert(warning.find("WARNING on line 2, column 3 of ") != sass::string::npos);
    assert(warning.find("diagnostic-source.scss:") != sass::string::npos);
    assert(warning.find("source warning") != sass::string::npos);
    assert(warning.find("2 |   color: red;") != sass::string::npos);
    assert(warning.find("  |   ^^^^^") != sass::string::npos);
    assert(warning.find("2:3") != sass::string::npos);
    assert(warning.find("root stylesheet") != sass::string::npos);
    logger.logstrm.str(sass::string());
    logger.addDeprecation(span, Logger::WARN_MATH_DIV, []() { return "source deprecation"; });
    const sass::string deprecation = logger.logstrm.str();
    assert(deprecation.find("DEPRECATION WARNING [slash-div] on line 2, column 3") != sass::string::npos);
    assert(deprecation.find("source deprecation") != sass::string::npos);
    assert(deprecation.find("2 |   color: red;") != sass::string::npos);
    assert(deprecation.find("  |   ^^^^^") != sass::string::npos);

    StackTraces traces;
    traces.emplace_back(span);
    span = SourceSpan();
    sass::ostream rendered;
    logger.writeStackTraces(rendered, traces);
    assert(rendered.str().find("2 |   color: red;") != sass::string::npos);
    assert(rendered.str().find("  |   ^^^^^") != sass::string::npos);
    assert(rendered.str().find("diagnostic-source.scss 2:3") != sass::string::npos);
  }

  void testInspectionAndLogging()
  {
    using namespace Sass;

    const SourceSpan span = SourceSpan::internal32("diagnostic-visitors.scss");
    const OutputOptions options(SASS_STYLE_EXPANDED, 10);
    Inspect numberOutput(options);
    Number number(span, 12.5, "px");
    number.accept(&numberOutput);
    assert(numberOutput.buffer() == "12.5px");
    assert(Inspect::PrintNumber(2.0, OutputOptions()) == "2");
    assert(Inspect::PrintChannel(tl::optional<double>(), OutputOptions()) == "none");

    Inspect valueOutput(options);
    Boolean yes(span, true);
    yes.accept(&valueOutput);
    assert(valueOutput.buffer() == "true");

    Inspect stringOutput(options);
    String quoted(span, "a\"b", true);
    quoted.accept(&stringOutput);
    assert(stringOutput.buffer() == "'a\"b'");

    Inspect listOutput(options);
    ValueVector values;
    values.emplace_back(SASS_MEMORY_NEW(Number, span, 1));
    values.emplace_back(SASS_MEMORY_NEW(Number, span, 2));
    List list(span, std::move(values), SASS_COMMA, true);
    list.accept(&listOutput);
    assert(listOutput.buffer() == "[1, 2]");

    sass::ostream wrapped;
    print_wrapped("first second\nthird", 6, wrapped);
    assert(wrapped.str() == "first\nsecond\nthird\n");

    Logger logger(false, false, 10, 40, SASS_STYLE_EXPANDED);
    assert(!logger.hasReportedWarning(Logger::WARN_CAPI_FN));
    logger.addWarning("a direct warning", Logger::WARN_CAPI_FN);
    assert(logger.logstrm.str().find("WARNING: a direct warning") != sass::string::npos);
    assert(logger.hasReportedWarning(Logger::WARN_CAPI_FN) == false);

    logger.addDebug("details", span);
    assert(logger.logstrm.str().find("DEBUG: details") != sass::string::npos);
    logger.addDeprecation(span, Logger::WARN_MATH_DIV, []() { return "slash warning"; });
    assert(logger.hasReportedWarning(Logger::WARN_MATH_DIV));
    int evaluations = 0;
    logger.addDeprecation(span, Logger::WARN_MATH_DIV, [&evaluations]() {
      ++evaluations;
      return "suppressed slash warning";
    });
    assert(evaluations == 0);
    assert(logger.suppressed == 1);
    assert(logger.logstrm.str().find("DEPRECATION WARNING [slash-div]") != sass::string::npos);

    Logger strictLogger(false, false, 10, 40, SASS_STYLE_EXPANDED);
    assert(!strictLogger.hasReportedWarning(Logger::WARN_STRICT_UNARY));
    strictLogger.addDeprecation(span, Logger::WARN_STRICT_UNARY, []() { return "strict warning"; });
    assert(strictLogger.hasReportedWarning(Logger::WARN_STRICT_UNARY));
    assert(!strictLogger.hasReportedWarning(Logger::WARN_MATH_DIV));
    assert(strictLogger.suppressed == 0);
    strictLogger.addDeprecation(span, Logger::WARN_STRICT_UNARY, [&evaluations]() {
      ++evaluations;
      return "suppressed strict warning";
    });
    assert(evaluations == 0);
    assert(strictLogger.suppressed == 1);
    assert(strictLogger.logstrm.str().find("DEPRECATION WARNING [strict-unary]") != sass::string::npos);

    logger.reported[Logger::WARN_RULE] = true;
    assert(!logger.hasReportedWarning(Logger::WARN_RULE));
    logger.setLogColumns(1);
    assert(logger.columns == 40);
    logger.setLogColumns(900);
    assert(logger.columns == 800);
  }

  void testRealCompilationDiagnostics()
  {
    const std::string source =
      "$gap: 3px;\n"
      "/*! preserved */\n"
      "@supports ((display: grid) and (not (color: red))) {\n"
      "  .panel:hover > .item {\n"
      "    width: calc(100% - $gap);\n"
      "    color: hsl(210, 50%, 50%, .5);\n"
      "    content: \"quoted\";\n"
      "  }\n"
      "}\n"
      "@media screen and (min-width: 20px) { .small { margin: 0 1px; } }\n"
      "@keyframes pulse { from { opacity: 0; } to { opacity: 1; } }\n";
    const std::string css = compileStyleSheet(source);
    assert(css.find("@supports") != std::string::npos);
    assert(css.find("calc(100% - 3px)") != std::string::npos);
    assert(css.find("@media screen") != std::string::npos);
    assert(css.find("@keyframes pulse") != std::string::npos);
    assert(css.find("/*! preserved */") != std::string::npos);
  }

}

int main()
{
  TEST_BEGIN();
  TEST_RUN(testExceptionFormatting());
  TEST_RUN(testEnvironmentReferences());
  TEST_RUN(testReplaceExpressionVisitor());
  TEST_RUN(testBorrowedOptionsAndSourceBackedDiagnostics());
  TEST_RUN(testInspectionAndLogging());
  TEST_RUN(testCssVisitorsAndOutput());
  TEST_RUN(testCalculationInspectionAndStatementConstructors());
  TEST_RUN(testRealCompilationDiagnostics());
  return TEST_END();
}
