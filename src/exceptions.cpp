/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#include "exceptions.hpp"

#include "ast_selectors.hpp"
#include "ast_colors.hpp"
#include "ast_values.hpp"
#include "extension.hpp"
#include <string.h>

#include <utility>

namespace Sass {

  /////////////////////////////////////////////////////////////////////////
  // This file is quite messy. Really last priority to polish this.
  /////////////////////////////////////////////////////////////////////////

  StringVector getKeyVector(
    const ValueFlatMap* names)
  {
    StringVector keys;
    if (names == nullptr) return keys;
    for (const auto& it : *names) {
      keys.push_back(it.first.orig());
    }
    return keys;
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  sass::string pluralize(
    const sass::string& singular,
    size_t size, const sass::string& plural)
  {
    if (size == 1) return singular;
    else if (!plural.empty()) return plural;
    else return singular + "s";
  }

  sass::string toSentence(
    const StringVector& names,
    const sass::string& conjunction,
    const sass::string& prefix,
    const sass::string& postfix,
    const uint8_t quote)
  {
    sass::string buffer;
    size_t L = names.size(), i = 0;
    auto it = names.begin();
    while (i < L) {
      // add conjugation
      if (i > 0) {
        if (i < L - 1) {
          buffer += ", ";
        }
        else {
          buffer += " ";
          buffer += conjunction;
          buffer += " ";
        }
      }
      buffer += prefix;
      if (quote) buffer += static_cast<char>(quote);
      buffer += *it;
      if (quote) buffer += static_cast<char>(quote);
      buffer += postfix;
      it++; i++;
    }
    return buffer;
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  namespace Exception {

    Base::Base(const sass::string& msg, BackTraces traces)
    : std::runtime_error(msg.c_str()), msg(msg),
      traces(traces.begin(), traces.end())
    { }

    Base::Base(const sass::string& msg, BackTraces traces, const SourceSpan& pstate)
      : Base(msg, std::move(traces))
    {
      Base::traces.push_back(pstate);
    }

    ParserException::ParserException(BackTraces traces, const sass::string& msg)
      : Base(msg, std::move(traces))
    { }

    RuntimeException::RuntimeException(
      BackTraces traces, const sass::string& msg)
      : Base(msg, std::move(traces))
    {}

    RuntimeException::RuntimeException(
      const sass::string& msg, BackTraces traces, const SourceSpan& pstate)
      : Base(msg, std::move(traces), pstate)
    {}

    UnitMismatch::UnitMismatch(BackTraces traces, const Number& lhs, const Number& rhs, bool inCalculation)
      : RuntimeException(std::move(traces), lhs.inspect() + " and " + rhs.inspect() +
        (inCalculation ? " are incompatible." : " have incompatible units."))
    {
      this->traces.push_back(lhs.pstate());
      this->traces.push_back(rhs.pstate());
    }

    UnitMissing::UnitMissing(BackTraces traces, const Number& number, const sass::string& unit, const sass::string& name)
      : SassScriptException(std::move(traces), name, "Expected " + number.inspect() + " to have unit \"" + unit + "\".")
    {
      this->traces.push_back(number.pstate());
    }

    UnitMissing::UnitMissing(BackTraces traces, const Number& number, const sass::string& unit)
      : SassScriptException(std::move(traces), "", "Expected " + number.inspect() + " to have unit \"" + unit + "\".")
    {
      this->traces.push_back(number.pstate());
    }

    InvalidParent::InvalidParent(Selector* parent, BackTraces traces, Selector* selector)
    : Base(def_msg, std::move(traces), selector->pstate()), parent(parent), selector(selector)
    {
      msg = "Selector \"" + parent->inspect() + "\""
        " can't be used as a parent in a compound selector.";
    }


    CustomImportError::CustomImportError(BackTraces traces, const sass::string& msg)
      : Base(msg, std::move(traces))
    { }

    CustomImportNotFound::CustomImportNotFound(BackTraces traces, const sass::string& file)
      : RuntimeException(std::move(traces), def_msg)
    {
      msg = "Can't find stylesheet \"" + file + "\".";
      msg += "\nAs requested by custom importer.";
    }

    CustomImportAmbigous::CustomImportAmbigous(BackTraces traces, const sass::string& file)
      : RuntimeException(std::move(traces), def_msg)
    {
      msg = "CustomImportAmbigous \"" + file + "\".";
      msg += "\nAs requested by custom importer.";
    }

    CustomImportLoadError::CustomImportLoadError(BackTraces traces, const sass::string& file)
      : RuntimeException(std::move(traces), def_msg)
    {
      msg = "CustomImportLoadError \"" + file + "\".";
      msg += "\nAs requested by custom importer.";
    }
    

    RecursionLimitError::RecursionLimitError()
      : Base(msg_recursion_limit, {}) {}

    RecursionLimitError::RecursionLimitError(BackTraces traces)
      : Base(msg_recursion_limit, std::move(traces)) {}

    EndlessExtendError::EndlessExtendError(BackTraces traces)
      : Base(def_msg, std::move(traces))
    {
      msg = "Extend is creating an absurdly big selector, aborting!";
    }
    SelectorTooLarge::SelectorTooLarge(BackTraces traces)
      : Base(def_msg, std::move(traces))
    {
      sass::sstream strm;
      strm << "Selector would expand to more than "
        << SassMaxSelectorPaths << " combinations, aborting!";
      msg = strm.str();
    }

    DuplicateKeyError::DuplicateKeyError(BackTraces traces, const Map& dup, const Value& org)
    : Base(def_msg, std::move(traces)), dup(dup), org(org)
    {
      // msg = "Duplicate key " + dup.get_duplicate_key()->inspect() + " in map (" + org.inspect() + ").";
      msg = "Duplicate key."; // dart-sass keeps it simple ...
    }

    static sass::string formatMixedParamGroups(const sass::string& first, const StringVector& others)
    {
      // RGB HWB
      sass::string msg(first);
      msg += " parameters may not be passed along with ";
      msg += toSentence(others, Strings::_or_);
      msg += " parameters.";
      return msg;
    }

    static sass::string formatUnknownNamedArgument(const StringVector& names)
    {
      sass::string msg("No ");
      msg += pluralize(Strings::argument, names.size());
      msg += " named ";
      msg += toSentence(names, Strings::_or_, "$");
      msg += ".";
      return msg;
    }

    static sass::string formatTooFewArguments(size_t given, size_t expected) {
      sass::ostream msg;
      msg << expected << " ";
      msg << pluralize("argument", expected);
      msg << " required, but only " << given << " ";
      msg << pluralize("was", given, "were");
      msg << " passed.";
      return msg.str();
    }

    static sass::string formatTooFewArguments(const ExpressionFlatMap* given, const Sass::EnvKeySet& expected) {
      StringVector superfluous;
      if (given) for (const auto& pair : *given) {
        if (expected.count(pair.first) == 0) {
          superfluous.emplace_back(pair.first.orig());
        }
      }
      return "No argument named " +
        toSentence(superfluous, "or", "$") + ".";
    }

    static sass::string formatTooFewArguments(const ValueFlatMap* superfluous) {
      return "No argument named " +
        toSentence(getKeyVector(superfluous), "or", "$") + ".";
    }


    TooFewArguments::TooFewArguments(BackTraces traces, size_t given, size_t expected)
      : RuntimeException(std::move(traces), formatTooFewArguments(given, expected))
    {}

    TooFewArguments::TooFewArguments(BackTraces traces, const ExpressionFlatMap* given, const Sass::EnvKeySet& expected)
      : RuntimeException(std::move(traces), formatTooFewArguments(given, expected))
    {}

    TooFewArguments::TooFewArguments(BackTraces traces, const ValueFlatMap* superflous)
      : RuntimeException(std::move(traces), formatTooFewArguments(superflous))
    {}

    static sass::string formatTooManyArguments(size_t given, size_t expected, bool positional = false) {
      sass::ostream msg;
      msg << "Only " << expected << " ";
      if (positional) msg << "positional ";
      msg << pluralize("argument", expected);
      msg << " allowed, but " << given << " ";
      msg << pluralize("was", given, "were");
      msg << " passed.";
      return msg.str();
    }

    static sass::string formatTooManyArguments(const ExpressionFlatMap* given, const Sass::EnvKeySet& expected) {
      StringVector superfluous;
      if (given) for (const auto& pair : *given) {
        if (expected.count(pair.first) == 0) {
          superfluous.emplace_back(pair.first.orig());
        }
      }
      return "No " + pluralize("parameter", superfluous.size()) + " named " +
        toSentence(superfluous, "or", "$") + ".";
    }

    // static sass::string formatTooManyArguments(const ValueFlatMap* given, const Sass::EnvKeySet& expected) {
    //   StringVector superfluous;
    //   for (const auto& pair : given) {
    //     if (expected.count(pair.first) == 0) {
    //       superfluous.emplace_back(pair.first.orig());
    //     }
    //   }
    //   return "No argument named " +
    //     toSentence(superfluous, "or", "$") + ".";
    // }

    static sass::string formatTooManyArguments(const ValueFlatMap* superfluous, bool parameter) {
      StringVector names = getKeyVector(superfluous);
      return sass::string("No ") + pluralize(parameter ? "parameter" : "argument", names.size()) + " named " +
        toSentence(names, "or", "$") + ".";
    }

    TooManyArguments::TooManyArguments(BackTraces traces, size_t given, size_t expected, bool positional)
      : RuntimeException(std::move(traces), formatTooManyArguments(given, expected, positional))
    {}

    TooManyArguments::TooManyArguments(BackTraces traces, const ExpressionFlatMap* given, const Sass::EnvKeySet& expected)
      : RuntimeException(std::move(traces), formatTooManyArguments(given, expected))
    {}

    TooManyArguments::TooManyArguments(BackTraces traces, const ValueFlatMap* superflous)
      : RuntimeException(std::move(traces), formatTooManyArguments(superflous, true))
    {}

    TooManyArguments::TooManyArguments(BackTraces traces, size_t given, const CallableSignature * signature, bool positional)
      : RuntimeException(std::move(traces), formatTooManyArguments(given, signature->maxArgs(), positional))
    {
    }

    NoAngleArgument::NoAngleArgument(BackTraces traces, const Value* value, const sass::string& name)
      : SassScriptException(std::move(traces), name, "Expected " + value->toString() + " to have an angle unit (deg, grad, rad, turn).")
    {}

    MustHaveArguments::MustHaveArguments(BackTraces traces, const sass::string& name)
      : RuntimeException(std::move(traces), name + "() must have at least one argument.")
    {}


    MissingArgument::MissingArgument(BackTraces traces, const EnvKey& name)
      : RuntimeException(std::move(traces), "Missing argument $" + name.norm() + ".")
    {}

    MissingArgument::MissingArgument(BackTraces traces, const sass::string & name)
      : RuntimeException(std::move(traces), "Missing argument $" + name + ".")
    {}

    ArgumentGivenTwice::ArgumentGivenTwice(BackTraces traces, const EnvKey& name)
      : RuntimeException(std::move(traces), "Argument $" + name.norm() + " was passed both by position and by name.")
    {}

    UnknownNamedArgument::UnknownNamedArgument(BackTraces traces, ValueFlatMap* names)
      : RuntimeException(std::move(traces), formatUnknownNamedArgument(getKeyVector(names)))
    {
    }

    MixedParamGroups::MixedParamGroups(BackTraces traces, const sass::string& first, const StringVector& others)
      : RuntimeException(std::move(traces), formatMixedParamGroups(first, others))
    {}

    InvalidCssValue::InvalidCssValue(BackTraces traces, const Value& val)
      : Base(val.inspect() + " isn't a valid CSS value.", std::move(traces), val.pstate())
    {}

    // Thrown when a parent selector with a suffix is used without any parent
    TopLevelParent::TopLevelParent(BackTraces traces, const SourceSpan& pstate)
      : Base("A top-level selector may not contain a parent selector with a suffix.", std::move(traces), pstate)
    {}

    // Thrown when a non-optional extend found nothing to extend
    UnsatisfiedExtend::UnsatisfiedExtend(BackTraces traces, const Extension* extension)
      : Base("The target selector was not found.\n"
        // Calling inspect to the placeholder is visible
        "Use \"@extend " + extension->target->inspect() +
        " !optional\" to avoid this error.",
        std::move(traces), extension->pstate)
    {}

    // Thrown when we extend across incompatible media contexts
    ExtendAcrossMedia::ExtendAcrossMedia(BackTraces traces, const Extension* extension)
      : Base("You may not @extend selectors across media queries.", std::move(traces))
    {}

    ExtendAcrossMedia::ExtendAcrossMedia(BackTraces traces, const Extender* extender)
      : Base("You may not @extend selectors across media queries.", std::move(traces))
    {}

    // Thrown when we encounter some IO error (mainly when handling files)
    IoError::IoError(BackTraces traces, const sass::string& msg, const sass::string& path)
      : Base(msg + " <" + path + "> (" + strerror(errno) + ")", std::move(traces))
    {}

    // Thrown when we find an unexpected UTF8 sequence
    InvalidUnicode::InvalidUnicode(const SourceSpan& pstate, BackTraces traces)
      : Base("Invalid UTF-8.", std::move(traces), pstate)
    {}

    SassScriptException::SassScriptException(
      BackTraces traces, const SourceSpan& pstate,
      const sass::string& msg, const sass::string& name) :
      Base(name.empty() ? msg : (name == "" ? "" : "$" + name + ": ") + msg, std::move(traces))
    {
    }

    SassScriptException::SassScriptException(
      BackTraces traces, const sass::string& name, const sass::string& msg) :
      Base(name.empty() ? msg : (name == "" ? "" : "$" + name + ": ") + msg, std::move(traces))
    {}

    SassScriptException::SassScriptException(const sass::string& msg,
      BackTraces traces, const SourceSpan& pstate, const sass::string& name) :
      Base(name.empty() ? msg : (name == "" ? "" : "$" + name + ": ") + msg, std::move(traces))
    {}


	DeprecatedColorAdjustFn::DeprecatedColorAdjustFn(
    Logger& logger,
    const ValueVector& arguments,
    const sass::string& name,
    const sass::string& prefix,
    const sass::string& secondarg) :
    RuntimeException(logger, "")
	{
    msg += "The function " + name + "() isn't in the sass:color module.\n\n";
    msg += "Recommendation: color.adjust(" + arguments[0]->inspect() +
      ", " + prefix + arguments[1]->inspect() + ")\n\n";
    msg += "More info: https://sass-lang.com/documentation/functions/color#" + name;
	}

  ModuleUnknown::ModuleUnknown(
    BackTraces traces,
    const sass::string& name) :
    RuntimeException(std::move(traces),
      "There is no module with namespace \"" + name + "\".")
  {}

  VariableUnknown::VariableUnknown(
    BackTraces traces,
    const EnvKey& name) :
    RuntimeException(std::move(traces),
      "Undefined variable.")
  {}

  ModuleAlreadyKnown::ModuleAlreadyKnown(
    BackTraces traces,
    const sass::string& name) :
    RuntimeException(std::move(traces),
      "There's already a module with"
      " namespace \"" + name + "\".")
	{}

  TardyAtRule::TardyAtRule(
    BackTraces traces,
    const sass::string& name) :
    RuntimeException(std::move(traces),
      name + " rules must be written"
      " before any other rules.")
  {}

  InvalidSassIdentifier::InvalidSassIdentifier(
    BackTraces traces,
    const sass::string& name) :
    RuntimeException(std::move(traces),
      "Invalid Sass identifier"
      " \"" + name + "\"")
  {}

  UnknownImport::UnknownImport(
    BackTraces traces) :
    RuntimeException(std::move(traces),
      "Can't find stylesheet to import.")
  {}

  AmbiguousImports::AmbiguousImports(BackTraces traces,
    sass::vector<ResolvedImport> imports) :
    RuntimeException(std::move(traces),
      "It's not clear which file to import.")
    {
      msg += " Found:\n";
      for (size_t i = 0, L = imports.size(); i < L; ++i)
      { msg += "  " + imports[i].imp_path + "\n"; }
    }


  
  IncompatibleCalcValue::IncompatibleCalcValue(
    BackTraces traces, const AstNode& value, const SourceSpan& pstate) :
    RuntimeException(std::move(traces), "Number " + value.toString()
      + " isn't compatible with CSS calculations.")
  {
    this->traces.push_back(pstate);
  }

  DuplicateKeyArgument::DuplicateKeyArgument(
    BackTraces traces, const ValueFlatMap* superfluous) :
    RuntimeException(std::move(traces), str_empty)
  {
    bool joiner = false;
    if (superfluous == nullptr)
    {

    }
    else
    {
      msg += pluralize("Argument", superfluous->size());
      for (const auto& kv : *superfluous)
      {
        if (joiner) msg = ",";
        this->traces.push_back(kv.second->pstate());
        msg += " $" + kv.first.norm();
        joiner = true;
      }
      msg += pluralize(" was", superfluous->size(), " were");
      msg += " passed both by position and by name.";
    }
  }

  OpNotCalcSafe::OpNotCalcSafe(BackTraces traces, const BinaryOpExpression* op) :
    RuntimeException(std::move(traces), "\"+\" and \"-\" must be surrounded by whitespace in calculations.")
  {
    this->traces.push_back(op->pstate());
    this->traces.push_back(op->opstate());
  }

  OpNotCalcSafe::OpNotCalcSafe(BackTraces traces, const Expression* op) :
    RuntimeException(std::move(traces), "\"+\" and \"-\" must be surrounded by whitespace in calculations.")
  {
    this->traces.push_back(op->pstate());
  }

  MissingMathOp::MissingMathOp(BackTraces traces, const Expression* op) :
    RuntimeException(std::move(traces), "Missing math operator.")
  {
    this->traces.push_back(op->pstate());
  }

  MissingMathOp::MissingMathOp(BackTraces traces, const Expression* lhs, const Expression* rhs) :
    RuntimeException(std::move(traces), "Missing math operator.")
  {
    this->traces.push_back(SourceSpan::delta(lhs->pstate(), rhs->pstate()));
  }

  InvalidDefaultNamespace::InvalidDefaultNamespace(BackTraces traces, const sass::string& name) :
    RuntimeException(std::move(traces), str_empty)
  {
    msg = "The default namespace \"" + name + "\" is not a valid Sass identifier.\n";
    msg += "\nRecommendation: add an \"as\" clause to define an explicit namespace.";
  }

  UndefinedOperation::UndefinedOperation(
    BackTraces traces, const SourceSpan& pstate,
    const Value* lhs, const Value* rhs, const sass::string& op)
    : Base("Undefined operation \"" + lhs->inspect()
      + " " + op + " " + rhs->inspect() + "\".",
      std::move(traces), pstate)
  {
    this->traces.push_back(pstate);
  }

  UndefinedOperation::UndefinedOperation(BackTraces traces, const SourceSpan& pstate, const Value* val, const sass::string& op, const sass::string& suffix)
    : Base("Undefined operation \"" +
        op + val->inspect() + suffix + "\".",
    std::move(traces), pstate)
    {
      this->traces.push_back(pstate);
  }

  MissingColorChannel::MissingColorChannel(BackTraces traces, const Color* color, const ColorChannel& channel)
    : SassScriptException("Because the CSS working group is still deciding on the best behavior, "
      "Sass doesn't currently support modifying missing channels (color: " +
      color->toCss() + ").", std::move(traces), color->pstate(), channel.name)
  {
    // this->traces.push_back(color->pstate());
  }

  static sass::string formatTooManyColorChannels(
    const ColorSpace& space, const Value& input, size_t size) {
    sass::sstream strm; strm << "The " << space.name()
      << " color space has " << space._channelSize << " "
      << (space._channelSize == 1 ? "channel" : "channels")
      << " but " << input.toString() << " has " << size << ".";
    return strm.str();
  }

  // Rename to mismatch (too few or too many)
  TooManyColorChannels::TooManyColorChannels(
    BackTraces traces, const ColorSpace& space,
    const Value& input, size_t size, const sass::string& name)
    : SassScriptException(std::move(traces), name,
      formatTooManyColorChannels(space, input, size))
  {}

  static sass::string formatTooManyColorSlashes(const Value& input) {
    sass::sstream strm; strm << "Only 2 slash-separated "
      << "elements allowed, but " << input.lengthAsList() << " "
      << pluralize("was", input.lengthAsList(), "were") << " passed.";
    return strm.str();
  }


  TooManyColorSlashes::TooManyColorSlashes(BackTraces traces,
    const Value& input, const sass::string& name)
    : SassScriptException(std::move(traces), name,
      formatTooManyColorSlashes(input))
  { }

  UnknownColorSpace::UnknownColorSpace(
    BackTraces traces, const String& value, const sass::string& name)
    : SassScriptException(std::move(traces), name, "Unknown color space \"" + value.toString() + "\".")
  {
    this->traces.push_back(value.pstate());
  }

}

}
