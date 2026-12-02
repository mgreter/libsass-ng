/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#include "ast_values.hpp"

#include "logger.hpp"
#include "fn_utils.hpp"
#include "exceptions.hpp"
#include "dart_helpers.hpp"
#include "ast_nodes.hpp"
#include "cssize.hpp"
#include "inspect.hpp"

#include <utility>

namespace Sass {

  // Shared depth counter for VALUE_NESTING_GUARD (see ast_def_macros.hpp)
  thread_local size_t valueNestingDepth = 0;

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  const double NaN = std::numeric_limits<double>::quiet_NaN();

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  AstNode* Value::simplify(Logger& logger) {
    CallStackFrame frame(logger, pstate());
    throw Exception::SassScriptException(logger, pstate(),
      "Value " + toString() + " can't be used in a calculation.");
  }

  // Only used for nth sass function
  // Single values act like lists with 1 item
  // Doesn't allow overflow of index (throw error)
  // Allows negative index but no overflow either
  Value* Value::getValueAt(Value* index, Logger& logger)
  {
    // Check out of boundary access
    sassIndexToListIndex(index, logger, "n");
    // Return single value
    return this;
  }

  // Only used for nth sass function
  // Doesn't allow overflow of index (throw error)
  // Allows negative index but no overflow either
  Value* Map::getValueAt(Value* index, Logger& logger)
  {
    return getPairAsList(sassIndexToListIndex(index, logger, "n"));
  }

  // Search the position of the given value
  size_t List::indexOf(Value* value) {
    return Sass::indexOf(elements(), value);
  }

  // Only used for nth sass function
  // Doesn't allow overflow of index (throw error)
  // Allows negative index but no overflow either
  Value* List::getValueAt(Value* index, Logger& logger)
  {
    return get(sassIndexToListIndex(index, logger, "n"));
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  sass::string Value::inspect(int precision, bool quotes) const
  {
    OutputOptions out(
      SASS_STYLE_NESTED,
      precision);
    Inspect i(out);
    i.inspect = true;
    i.quotes = quotes;
    // Inspect must be const, accept isn't
    const_cast<Value*>(this)->accept(&i);
    return i.get_buffer();
  }

  sass::string Value::toCss(bool quote) const
  {
    OutputOptions out(
      SASS_STYLE_TO_CSS,
      SassDefaultPrecision);
    Cssize i(out);
    i.quotes = quote;
    // Inspect must be const, accept isn't
    const_cast<Value*>(this)->accept(&i);
    return i.get_buffer();
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  CustomError::CustomError(
    const SourceSpan& pstate,
    const sass::string& msg) :
    Value(pstate),
    message_(msg)
  {}

  CustomError::CustomError(const CustomError* ptr)
    : Value(ptr), message_(ptr->message_)
  {}

  /////////////////////////////////////////////////////////////////////////

  bool CustomError::operator==(const Value& rhs) const
  {
    if (auto right = rhs.isaCustomError()) {
      return *this == *right;
    }
    return false;
  }

  bool CustomError::operator==(const CustomError& rhs) const
  {
    return message() == rhs.message();
  }

  /////////////////////////////////////////////////////////////////////////

  void CustomError::accept(ValueVisitor<void>* visitor) {
    throw std::runtime_error("CustomError::accept<void> not implemented");
  }
  Value* CustomError::accept(ValueVisitor<Value*>* visitor) {
    throw std::runtime_error("CustomError::accept<Value> not implemented");
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  CustomWarning::CustomWarning(
    const SourceSpan& pstate,
    const sass::string& msg) :
    Value(pstate),
    message_(msg)
  {}

  CustomWarning::CustomWarning(const CustomWarning* ptr)
    : Value(ptr), message_(ptr->message_)
  {}

  /////////////////////////////////////////////////////////////////////////

  bool CustomWarning::operator==(const Value& rhs) const
  {
    if (auto right = rhs.isaCustomWarning()) {
      return *this == *right;
    }
    return false;
  }

  bool CustomWarning::operator==(const CustomWarning& rhs) const
  {
    return message() == rhs.message();
  }

  /////////////////////////////////////////////////////////////////////////

  void CustomWarning::accept(ValueVisitor<void>* visitor) {
    throw std::runtime_error("CustomWarning::accept<void> not implemented");
  }
  Value* CustomWarning::accept(ValueVisitor<Value*>* visitor) {
    throw std::runtime_error("CustomWarning::accept<Value> not implemented");
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Value constructor
  // Must move arguments
  Calculation::Calculation(
    const SourceSpan& pstate,
    const sass::string& name,
    sass::vector<AstNodeObj>&& args) :
    Value(pstate),
    name_(name),
    arguments_(args)
  {}

  // Copy constructor (doesn't seem to be used)
  Calculation::Calculation(const Calculation* ptr)
    : Value(ptr),
      name_(ptr->name_),
      arguments_(ptr->arguments_)
  {}

  /// Returns whether [character] intrinsically needs parentheses if it appears
  /// in the unquoted string argument of a `calc()` being embedded in another
  /// calculation.
  static bool _charNeedsParentheses(uint8_t character)
  {
    return Character::isWhitespace(character)
      || character == Character::$asterisk
      || character == Character::$slash;
  }


  /// Returns whether [text] needs parentheses if it's the contents of a
  /// `calc()` being embedded in another calculation.
  static bool _needsParentheses(const sass::string& text)
  {
    uint8_t first = static_cast<uint8_t>(text[0]);
    if (_charNeedsParentheses(first)) return true;
    auto couldBeVar = text.size() >= 4 &&
      Character::characterEqualsIgnoreCase(first, Character::$v);

    if (text.size() < 2) return false;
    uint8_t second = static_cast<uint8_t>(text[1]);
    if (_charNeedsParentheses(second)) return true;
    couldBeVar = couldBeVar && Character::characterEqualsIgnoreCase(second, Character::$a);

    if (text.size() < 3) return false;
    uint8_t third = static_cast<uint8_t>(text[2]);
    if (_charNeedsParentheses(third)) return true;
    couldBeVar = couldBeVar && Character::characterEqualsIgnoreCase(third, Character::$r);

    if (text.size() < 4) return false;
    uint8_t fourth = static_cast<uint8_t>(text[3]);
    if (couldBeVar && fourth == Character::$lparen) return true;
    if (_charNeedsParentheses(fourth)) return true;

    for (size_t i = 4; i < text.size(); i++) {
      if (_charNeedsParentheses(static_cast<uint8_t>(text[i]))) return true;
    }
    return false;
  }


  AstNode* Calculation::simplify(Logger& logger)
  {
    if (name_ == str_calc && arguments_.size() == 1) {
      const AstNode* arg = arguments_[0];
      const String* str = dynamic_cast<const String*>(arg);
      if (str != nullptr && str->hasQuotes() == false) {
        if (_needsParentheses(str->value())) {
          return SASS_MEMORY_NEW(String, pstate_,
            "(" + str->value() + ")", false);
        }
      }
      return arguments_[0];
    }
    // Or return ourself again
    return this;
  }

  // Calculation arguments are values (numbers, strings, operations or
  // nested calculations). Compare and hash them structurally like dart-sass.
  static bool calcArgEquals(const AstNode* lhs, const AstNode* rhs)
  {
    if (lhs == rhs) return true;
    if (lhs == nullptr || rhs == nullptr) return false;
    const Value* lval = dynamic_cast<const Value*>(lhs);
    const Value* rval = dynamic_cast<const Value*>(rhs);
    return lval && rval && *lval == *rval;
  }

  static size_t calcArgHash(const AstNode* node)
  {
    const Value* value = dynamic_cast<const Value*>(node);
    return value ? value->hash() : 0;
  }

  // Equal if same name and equal arguments (dart-sass semantics)
  bool Calculation::operator==(const Value& rhs) const
  {
    if (this == &rhs) return true;
    const Calculation* other = rhs.isaCalculation();
    if (other == nullptr) return false;
    if (name_ != other->name_) return false;
    if (arguments_.size() != other->arguments_.size()) return false;
    VALUE_NESTING_GUARD();
    for (size_t i = 0; i < arguments_.size(); i++) {
      if (!calcArgEquals(arguments_[i], other->arguments_[i])) return false;
    }
    return true;
  }

  Value* Calculation::plus(const Value* other, Logger& logger, const SourceSpan& pstate) const
  {
    if (auto str = other->isaString())
      return Value::plus(str, logger, pstate);
    throw Exception::UndefinedOperation(
      logger, pstate, this, other, "+");
  }

  Value* Calculation::minus(const Value* other, Logger& logger, const SourceSpan& pstate) const
  {
    if (auto str = other->isaString())
      return Value::minus(str, logger, pstate);
    throw Exception::UndefinedOperation(
      logger, pstate, this, other, "-");
  }

  // The SassScript unary `+` operation.
  Value* Calculation::unaryPlus(Logger& logger, const SourceSpan& pstate) const
  {
    throw Exception::UndefinedOperation(
      logger, pstate, this, "+");
  }

  // The SassScript unary `-` operation.
  Value* Calculation::unaryMinus(Logger& logger, const SourceSpan& pstate) const
  {
    throw Exception::UndefinedOperation(
      logger, pstate, this, "-");
  }

  // Must be consistent with operator== (name and arguments)
  size_t Calculation::hash() const
  {
    VALUE_NESTING_GUARD();
    size_t hash = 0;
    hash_start(hash, typeid(Calculation).hash_code());
    hash_combine(hash, name_);
    for (const auto& arg : arguments_) {
      hash_combine(hash, calcArgHash(arg));
    }
    return hash;
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  Null::Null(const SourceSpan& pstate)
    : Value(pstate)
  {}

  Null::Null(const Null* ptr)
    : Value(ptr)
  {}

  bool Null::operator==(const Value& rhs) const
  {
    return rhs.isNull();
  }

  size_t Null::hash() const
  {
    return typeid(Null).hash_code();
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////


  /////////////////////////////////////////////////////////////////////////
  // Implement value operators for color
  /////////////////////////////////////////////////////////////////////////


  Value* Color::plus(const Value* other, Logger& logger, const SourceSpan& pstate) const
  {
    if (other->isaNumber() || other->isaColor()) {
      throw Exception::UndefinedOperation(
        logger, pstate, this, other, "+");
    }
    return Value::plus(other, logger, pstate);
  }

  Value* Color::minus(const Value* other, Logger& logger, const SourceSpan& pstate) const
  {
    if (other->isaNumber() || other->isaColor()) {
      throw Exception::UndefinedOperation(
        logger, pstate, this, other, "-");
    }
    return Value::minus(other, logger, pstate);
  }

  Value* Color::dividedBy(const Value* other, Logger& logger, const SourceSpan& pstate) const
  {
    if (other->isaNumber() || other->isaColor()) {
      throw Exception::UndefinedOperation(
        logger, pstate, this, other, "/");
    }
    return Value::dividedBy(other, logger, pstate);
  }

  Value* Color::modulo(const Value* other, Logger& logger, const SourceSpan& pstate) const
  {
    throw Exception::UndefinedOperation(
      logger, pstate, this, other, "%");
  }

  Value* Color::remainder(const Value* other, Logger& logger, const SourceSpan& pstate) const
  {
    throw Exception::UndefinedOperation(
      logger, pstate, this, other, "%%");
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Value constructor
  Number::Number(
    const SourceSpan& pstate,
    double value,
    const sass::string& units) :
    Value(pstate),
    Units(units),
    value_(value),
    lhsAsSlash_(),
    rhsAsSlash_()
  {}

  // Value constructor
  Number::Number(
    const SourceSpan& pstate,
    double value,
    Units units) :
    Value(pstate),
    Units(std::move(units)),
    value_(value),
    lhsAsSlash_(),
    rhsAsSlash_()
  {}


  // Copy constructor
  Number::Number(const Number* ptr, bool childless) :
    Value(ptr),
    Units(ptr),
    value_(ptr->value_)
  {
    if (childless == false) {
      lhsAsSlash(ptr->lhsAsSlash_);
      rhsAsSlash(ptr->rhsAsSlash_);
    }
  }

  Number::Number(const Number* ptr, const SourceSpan& pstate) :
    Value(pstate),
    Units(ptr),
    value_(ptr->value_),
    lhsAsSlash_(ptr->lhsAsSlash_),
    rhsAsSlash_(ptr->rhsAsSlash_)
  {}

  /////////////////////////////////////////////////////////////////////////
  // Implement base value equality comparator
  /////////////////////////////////////////////////////////////////////////

  // Helper to determine if we can work with both numbers directly
  static bool isSimpleNumberComparison(const Number& lhs, const Number& rhs)
  {
    // Gather statistics from the units
    size_t l_n_count = lhs.numerators.size();
    size_t r_n_count = rhs.numerators.size();
    size_t l_d_count = lhs.denominators.size();
    size_t r_d_count = rhs.denominators.size();
    size_t l_count = l_n_count + l_d_count;
    size_t r_count = r_n_count + r_d_count;

    // Old ruby sass behavior (deprecated)
    if (l_count == 0) return true;
    if (r_count == 0) return true;

    // check if both sides have exactly the same units
    if (l_n_count == r_n_count && l_d_count == r_d_count) {
      return (lhs.numerators == rhs.numerators)
        && (lhs.denominators == rhs.denominators);
    }

    return false;
  }
  // EO isSimpleNumberComparison

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  bool Number::operator==(const Value& rhs) const
  {
    if (const Number* number = rhs.isaNumber()) {
      return *this == *number;
    }
    return false;
  }

  bool Number::operator==(const Number& rhs) const
  {
    if (isUnitless() && rhs.isUnitless()) {
      return fuzzyEqualsNumber(value(), rhs.value());
    }
    // Ignore units in certain cases
    // if (isSimpleNumberComparison(*this, rhs)) {
    //   return NEAR_EQUAL(value(), rhs.value());
    // }
    // Otherwise we need copies
    Number l(*this), r(rhs);
    // Reduce and normalize
    l.reduce(); r.reduce();
    l.normalize(); r.normalize();
    // Ensure both have same units
    return l.Units::operator==(r) &&
      fuzzyEqualsNumber(l.value(), r.value());
  }

  size_t Number::hash() const
  {
    if (hash_ == 0) {
      // Must be consistent with `operator==`, which compares reduced and
      // normalized values fuzzily (e.g. `1in == 96px`, `0.1 + 0.2 == 0.3`).
      // Like dart-sass (`fuzzyHashCode` of the canonical value) we hash the
      // canonical value rounded to the comparison epsilon. After reducing
      // and normalizing, equal numbers also have identical units.
      if (isUnitless()) {
        hash_start(hash_, _fuzzyHash(value_));
      }
      else {
        Number canonical(*this);
        canonical.reduce();
        canonical.normalize();
        hash_start(hash_, _fuzzyHash(canonical.value()));
        for (const auto& numerator : canonical.numerators)
          hash_combine(hash_, numerator);
        for (const auto& denominator : canonical.denominators)
          hash_combine(hash_, denominator);
      }
    }
    return hash_;
  }

  // Hash a value rounded to the epsilon used for number equality
  size_t Number::_fuzzyHash(double value)
  {
    // Like dart-sass `fuzzyHashCode`, infinity and NaN as they are
    if (!std::isfinite(value)) return std::hash<double>{}(value);
    double rounded = sass::round(value * sass::iepsilon);
    // Fold negative zero into zero (MSVC hashes the raw bytes)
    if (rounded == 0.0) rounded = 0.0;
    return std::hash<double>{}(rounded);
  }

  /////////////////////////////////////////////////////////////////////////
  // Implement value comparators for number
  /////////////////////////////////////////////////////////////////////////

  bool Number::greaterThan(const Value* other, Logger& logger, const SourceSpan& pstate) const
  {
    if (const Number* rhs = other->isaNumber()) {
      // Ignore units in certain cases
      if (isSimpleNumberComparison(*this, *rhs)) {
        return fuzzyGreaterThanNumber(value(), rhs->value());
      }
      // Otherwise we need copies
      Number l(*this), r(*rhs);
      // Reduce and normalize
      l.reduce(); r.reduce();
      l.normalize(); r.normalize();
      // Ensure both have same units
      if (l.Units::operator==(r)) {
        return fuzzyGreaterThanNumber(l.value(), r.value());
      }
      // Throw error, unit are incompatible
      CallStackFrame csf(logger, pstate);
      throw Exception::UnitMismatch(
        logger, this, rhs);
    }
    throw Exception::UndefinedOperation(
      logger, pstate, this, other, ">");
  }
  // EO greaterThan

  bool Number::greaterThanOrEquals(const Value* other, Logger& logger, const SourceSpan& pstate) const
  {
    if (const Number* rhs = other->isaNumber()) {
      // Ignore units in certain cases
      if (isSimpleNumberComparison(*this, *rhs)) {
        return fuzzyGreaterThanOrEqualsNumber(value(), rhs->value());
      }
      // Otherwise we need copies
      Number l(*this), r(*rhs);
      // Reduce and normalize
      l.reduce(); r.reduce();
      l.normalize(); r.normalize();
      // Ensure both have same units
      if (l.Units::operator==(r)) {
        return fuzzyGreaterThanOrEqualsNumber(l.value(), r.value());
      }
      // Throw error, unit are incompatible
      CallStackFrame csf(logger, pstate);
      throw Exception::UnitMismatch(
        logger, this, rhs);
    }
    throw Exception::UndefinedOperation(
      logger, pstate, this, other, ">=");
  }
  // EO greaterThanOrEquals

  bool Number::lessThan(const Value* other, Logger& logger, const SourceSpan& pstate) const
  {
    if (const Number* rhs = other->isaNumber()) {
      // Ignore units in certain cases
      if (isSimpleNumberComparison(*this, *rhs)) {
        return fuzzyLessThanNumber(value(), rhs->value());
      }
      // Otherwise we need copies
      Number l(*this), r(*rhs);
      // Reduce and normalize
      l.reduce(); r.reduce();
      l.normalize(); r.normalize();
      // Ensure both have same units
      if (l.Units::operator==(r)) {
        return fuzzyLessThanNumber(l.value(), r.value());
      }
      // Throw error, unit are incompatible
      CallStackFrame csf(logger, pstate);
      throw Exception::UnitMismatch(
        logger, this, rhs);
    }
    throw Exception::UndefinedOperation(
      logger, pstate, this, other, "<");
  }
  // EO lessThan

  bool Number::lessThanOrEquals(const Value* other, Logger& logger, const SourceSpan& pstate) const
  {
    if (const Number* rhs = other->isaNumber()) {
      // Ignore units in certain cases
      if (isSimpleNumberComparison(*this, *rhs)) {
        return fuzzyLessThanOrEqualsNumber(value(), rhs->value());
      }
      // Otherwise we need copies
      Number l(*this), r(*rhs);
      // Reduce and normalize
      l.reduce(); r.reduce();
      l.normalize(); r.normalize();
      // Ensure both have same units
      if (l.Units::operator==(r)) {
        return fuzzyLessThanOrEqualsNumber(l.value(), r.value());
      }
      // Throw error, unit are incompatible
      CallStackFrame csf(logger, pstate);
      throw Exception::UnitMismatch(
        logger, this, rhs);
    }
    throw Exception::UndefinedOperation(
      logger, pstate, this, other, "<=");
  }
  // EO lessThanOrEquals

  /////////////////////////////////////////////////////////////////////////
  // Helper functions to do the raw value operations
  /////////////////////////////////////////////////////////////////////////


  // Local functions that implement the value operation
  inline static double add(double x, double y) { return x + y; }
  inline static double sub(double x, double y) { return x - y; }
  inline static double mul(double x, double y) { return x * y; }
  inline static double div(double x, double y) { return x / y; }
  inline static double mod(double x, double y)
  {

    // ToDo: move this special case to mod operator
//          else if (op == mod && std::isinf(rval) && std::isinf(copy->value())) {
//      copy->value(std::numeric_limits<double>::quiet_NaN());
//      }

    //if (std::isinf(x) && std::isinf(y)) {
    //  return NaN;
    //}

    // Always the case in dart sass
    if (std::isinf(x)) return NaN;
    // Next case is a bit complicated and not super well defined in Math
    if (std::isinf(y) && std::signbit(y) != std::signbit(x)) return NaN;

    // if ((x > 0 && y < 0) || (x < 0 && y > 0)) {
    if (std::signbit(x) != std::signbit(y)) {
      // Dart always return this as positive zero
      double ret = std::fmod(x, y);
      return ret ? ret + y : 0;
    }
    else {
      double ret = std::fmod(x, y);
      // Dart also returns zero results as positive zero
      return ret + 0.0;
    }
  }
  inline static double rem(double x, double y)
  {
    // if ((x > 0 && y < 0) || (x < 0 && y > 0)) {
    if (std::signbit(x) != std::signbit(y)) {
      // Dart always return this as negative zero
      double ret = std::remainder(x, y);
      return ret ? ret + y : -0;
    }
    else {
      return std::remainder(x, y);
    }
  }

  /////////////////////////////////////////////////////////////////////////
  // Implement value operators for number
  /////////////////////////////////////////////////////////////////////////

  Number* Number::operate(double (*op)(double, double), const Number& rhs, Logger& logger, const SourceSpan& pstate) const
  {

    size_t l_n_units = numerators.size();
    size_t l_d_units = denominators.size();
    size_t r_n_units = rhs.numerators.size();
    size_t r_d_units = rhs.denominators.size();
    size_t l_units = l_n_units + l_d_units;
    size_t r_units = r_n_units + r_d_units;

    // Multiplication and division concatenate the units of both sides
    // (reducing can only cancel them), so bound the combined count.
    if ((op == mul || op == div) && l_units + r_units > SassMaxNumberUnits) {
      sass::sstream msg;
      msg << "Number has too many units (more than " << SassMaxNumberUnits << ").";
      // The exception doesn't use `pstate`, the frame adds the location
      CallStackFrame csf(logger, pstate);
      throw Exception::SassScriptException(msg.str(), logger, pstate);
    }

    double lval = value();
    double rval = rhs.value();

    // Catch modulo by zero
    /*if (op == mod && rval == 0) {
      return SASS_MEMORY_NEW(Number, pstate,
        std::numeric_limits<double>::quiet_NaN());
    }
    // Catch division by zero
    else */ if (op == div && rval == 0) {
      Units units(this); // Copy left units
      units.numerators.insert(units.numerators.end(),
        rhs.denominators.begin(), rhs.denominators.end());
      units.denominators.insert(units.denominators.end(),
        rhs.numerators.begin(), rhs.numerators.end());
      // Do a logical XOR to have one or the other side negative
      if (std::signbit(lval) != std::signbit(rval)) return SASS_MEMORY_NEW(
        Number, pstate, - std::numeric_limits<double>::infinity(), units);
      else if (lval != 0) return SASS_MEMORY_NEW(Number, pstate,
        std::numeric_limits<double>::infinity(), units);
      else return SASS_MEMORY_NEW(Number, pstate,
        std::numeric_limits<double>::quiet_NaN(), units);
    }

    // Simplest case with no units
    // Just operate on the values
    if (r_units == 0 && l_units <= 1) {
      Number* copy = SASS_MEMORY_NEW(Number, this, pstate);
      copy->value(op(lval, rval));
      return copy;
    }
    // Left hand has no unit, so we can just copy
    // the units from the right hand side. If units
    // are not compatible, op function will throw!
    if (l_units == 0 && r_units == 1) {
      Number* copy = SASS_MEMORY_NEW(Number, this, pstate);
      copy->value(op(lval, rval));
      // Switch units for division
      if (op == div) {
        copy->numerators = rhs.denominators;
        copy->denominators = rhs.numerators;
      }
      else {
        copy->numerators = rhs.numerators;
        copy->denominators = rhs.denominators;
      }
      return copy;
    }
    // Both sides have exactly one unit
    // Most used case, so optimize it too!
    if (l_units == 1 && r_units == 1) {
      if (numerators == rhs.numerators) {
        if (denominators == rhs.denominators) {
          Number* copy = SASS_MEMORY_NEW(Number, this, pstate);
          copy->value(op(lval, rval));

          if (op == div) {
            copy->numerators.clear();
            copy->denominators.clear();
          }
          else if (op == mul) {
            copy->numerators.insert(copy->numerators.end(),
              rhs.numerators.begin(), rhs.numerators.end());
            copy->denominators.insert(copy->denominators.end(),
              rhs.denominators.begin(), rhs.denominators.end());
          }
          return copy;
        }
      }
    }

    // Otherwise we go into the generic operation
    NumberObj copy = SASS_MEMORY_NEW(Number, this, pstate);

    // std::cerr << "OPERATE " << inspect() << " " << rhs.inspect() << "\n";

    // Move right units for some operations if left has none yet
    if (isUnitless() && (op == add || op == sub || op == mod)) {
      copy->numerators = rhs.numerators;
      copy->denominators = rhs.denominators;
    }

    if (op == mul) {
      // Multiply the values
      copy->value(op(lval, rval));
      // Add all units for multiplications
      copy->numerators.insert(copy->numerators.end(),
        rhs.numerators.begin(), rhs.numerators.end());
      copy->denominators.insert(copy->denominators.end(),
        rhs.denominators.begin(), rhs.denominators.end());
      // Do logical unit cleanup
      copy->reduce();
    }
    else if (op == div) {
      // Divide the values
      copy->value(op(lval, rval));
      // Add reversed units for division
      copy->numerators.insert(copy->numerators.end(),
        rhs.denominators.begin(), rhs.denominators.end());
      copy->denominators.insert(copy->denominators.end(),
        rhs.numerators.begin(), rhs.numerators.end());
      // Do logical unit cleanup
      copy->reduce();
    }
    else {
      // Only needed if at least two units are used
      // Can work directly if both sides are equal
      Number left(this), right(rhs);
      left.reduce(); right.reduce();
      // Get the necessary conversion factor
      double f(right.getUnitConversionFactor(left));
      // Returns zero on incompatible units
      if (f == 0.0) {
        CallStackFrame csf(logger, pstate);
        throw Exception::UnitMismatch(
          logger, left, right);
      }
      // Now apply the conversion factor
      copy->value(op(lval, right.value() * f));
    }

    //std::cerr << "RESULT " << copy->inspect() << "\n";
    return copy.detach();
  }
  // EO operate

  Value* Number::plus(const Value* other, Logger& logger, const SourceSpan& pstate) const
  {
    if (const Number* nr = other->isaNumber()) {
      return operate(add, *nr, logger, pstate);
    }
    // May return a string instead
    if (!other->isaColor()) return
      Value::plus(other, logger, pstate);
    throw Exception::UndefinedOperation(
      logger, pstate, this, other, "+");
  }
  // EO plus

  Value* Number::minus(const Value* other, Logger& logger, const SourceSpan& pstate) const
  {
    if (const Number* nr = other->isaNumber()) {
      return operate(sub, *nr, logger, pstate);
    }
    // May return a string instead
    if (!other->isaColor()) return
      Value::minus(other, logger, pstate);
    throw Exception::UndefinedOperation(
      logger, pstate, this, other, "-");
  }
  // EO minus

  Number* Number::times(const Value* other, Logger& logger, const SourceSpan& pstate) const
  {
    if (const Number* nr = other->isaNumber()) {
      return operate(mul, *nr, logger, pstate);
    }
    // Implementation always errors
    // if (!other->isaColor()) return
    //   Value::times(other, logger, pstate);
    throw Exception::UndefinedOperation(
      logger, pstate, this, other, "*");
  }
  // EO times

  Number* Number::modulo(const Value* other, Logger& logger, const SourceSpan& pstate) const
  {
    if (const Number* nr = other->isaNumber()) {
      return operate(mod, *nr, logger, pstate);
    }
    throw Exception::UndefinedOperation(
      logger, pstate, this, other, "%");
  }
  // EO modulo

  Number* Number::remainder(const Value* other, Logger& logger, const SourceSpan& pstate) const
  {
    if (const Number* nr = other->isaNumber()) {
      return operate(rem, *nr, logger, pstate);
    }
    throw Exception::UndefinedOperation(
      logger, pstate, this, other, "%%");
  }
  // EO remainder

  Value* Number::dividedBy(const Value* other, Logger& logger, const SourceSpan& pstate) const
  {
    if (const Number* nr = other->isaNumber()) {
      if (!nr->hasUnits()) {
        // IEEE 754 division (like dart-sass) also covers division by
        // zero: x / ±0 is ±infinity with the sign of x times the sign
        // of the zero, and 0 / 0 or NaN / 0 is NaN.
        static_assert(std::numeric_limits<double>::is_iec559,
          "IEEE 754 doubles are required for division by zero");
        return SASS_MEMORY_NEW(Number,
          pstate, value() / nr->value(), this);
      }
      else {
        return operate(div, *nr, logger, pstate);
      }
    }
    return Value::dividedBy(other, logger, pstate);
  }
  // EO dividedBy

  /////////////////////////////////////////////////////////////////////////
  // Implement unary operations for base value class
  /////////////////////////////////////////////////////////////////////////

  Number* Number::unaryPlus(Logger& logger, const SourceSpan& pstate) const
  {
    return SASS_MEMORY_COPY(this);
  }

  Number* Number::unaryMinus(Logger& logger, const SourceSpan& pstate) const
  {
    Number* cpy = SASS_MEMORY_COPY(this);
    cpy->value(cpy->value() * -1.0);
    return cpy;
  }

  /////////////////////////////////////////////////////////////////////////
  // Implement number specific assertions
  /////////////////////////////////////////////////////////////////////////

  int64_t Number::assertInt(Logger& logger, const sass::string& name) const
  {
    if (fuzzyIsInt(value_, logger.epsilon)) {
      // Like the Dart VM, saturate instead of overflowing (`llround`
      // is undefined for values outside of the int64 range).
      if (value_ >= 9223372036854775807.0) return INT64_MAX;
      if (value_ <= -9223372036854775808.0) return INT64_MIN;
      return static_cast<int64_t>(std::llround(value_));
    }
    SourceSpan span(this->pstate());
    CallStackFrame csf(logger, span);
    throw Exception::SassScriptException(
      inspect() + " is not an int.",
      logger, span, name);
  }

  // Asserts that [number] is a percentage or has no units, and normalizes the
  // value. If [number] has no units, its value is clamped to be greater than `0`
  // or less than [max] and returned. If [number] is a percentage, it's scaled to
  // be within `0` and [max]. Otherwise, this throws a [SassScriptException].
  // [name] is used to identify the argument in the error message.
  double Number::assertPercentageOrUnitless(Logger& logger, double max, const sass::string& name) const
  {
    double rv = 0.0;
    if (!hasUnits()) { rv = value(); }
    else if (unit_percent == this) {
      rv = max * value() / 100;
    }
    else {
      SourceSpan span(this->pstate());
      CallStackFrame csf(logger, span);
      throw Exception::SassScriptException(logger, name,
        "Expected " + inspect() + " to have unit \"%\" or no units.");
    }
    // if (value < 0.0) return 0.0;
    // if (value > max) return max;
    return rv;

  }

  Number* Number::assertNumberStrictWithoutUnit(Logger& logger, const sass::string& name)
  {
    if (!hasUnits()) return this;
    SourceSpan span(this->pstate());
    CallStackFrame csf(logger, span);
    throw Exception::SassScriptException(logger, name,
      "Expected " + inspect() + " to have no units.");
  }

  const Number* Number::assertNumberStrictWithoutUnit(Logger& logger, const sass::string& name) const
  {
    if (!hasUnits()) return this;
    SourceSpan span(this->pstate());
    CallStackFrame csf(logger, span);
    throw Exception::SassScriptException(logger, name,
      "Expected " + inspect() + " to have no units.");
  }

  void Number::assertNoUnits(Logger& logger, const sass::string& name) const
  {
    if (numerators.empty() && denominators.empty()) return;
    SourceSpan span(this->pstate());
    CallStackFrame csf(logger, span);
    throw Exception::SassScriptException(logger, name,
      "Expected " + inspect() + " to have no units.");
  }

  Number* Number::assertHasUnits(Logger& logger, const sass::string& unit, const sass::string& name)
  {
    if (hasUnit(unit)) return this;
    SourceSpan span(this->pstate());
    CallStackFrame csf(logger, span);
    throw Exception::SassScriptException(logger, name,
      "Expected " + inspect() + " to have unit \"" + unit + "\".");
  }


  double Number::assertRange(Logger& logger, double min, double max, const Units& units, const sass::string& name) const
  {
    if (!fuzzyCheckRange(value_, min, max, logger.epsilon)) {
      sass::sstream msg;
      msg << "Expected " << inspect() << " to be within "
        << min << units.unit() << " and "
        << max << units.unit() << ".";
      SourceSpan span(this->pstate());
      CallStackFrame csf(logger, span);
      throw Exception::SassScriptException(
        logger, name, msg.str());
    }
    return value_;
  }

  double Number::valueInRange(Logger& logger, double min, double max, const sass::string& name) const
  {
    auto rv = fuzzyCheckRangeVal(value(),
      min, max, logger.epsilon);
    if (rv.has_value()) return rv.value();
    sass::sstream msg; msg << "Expected "
      << inspect() + " to be within "
      << min << unit() << " and "
      << max << unit() << ".";
    throw Exception::SassScriptException(
      msg.str(), logger, pstate(), name);

  }

  double Number::valueInRangeWithUnit(Logger& logger, double min, double max, const sass::string& name, const Units& units) const
  {
    auto rv = fuzzyCheckRangeVal(value(),
      min, max, logger.epsilon);
    if (rv.has_value()) return rv.value();
    sass::sstream msg; msg << "Expected "
      << inspect() + " to be within "
      << min << units.unit() << " and "
      << max << units.unit() << ".";
    throw Exception::SassScriptException(
      msg.str(), logger, pstate(), name);
  }

  const Number* Number::checkPercent(Logger& logger, const sass::string& name, const SourceSpan& pstate) const
  {
    if (!hasUnit("%")) {
      logger.addDeprecation(pstate, Logger::WARN_NUMBER_PERCENT, [&]() {
        sass::string txt = "$" + name + ": ";
        txt += "Passing a number without unit % (" + inspect() + ") is deprecated.\n";
        txt += "\nTo preserve current behavior: " + unitSuggestion(name, "%") + "\n";
        txt += "\nMore info: https://sass-lang.com/d/function-units";
        return txt;
      });
    }
    return this;
  }

  const double NANR = std::numeric_limits<double>::quiet_NaN();
  const double INFNR = std::numeric_limits<double>::infinity();

  double Number::roundWithStep(const Number* step, Round::RNDSTRAT strategy) const
  {
    // Special cases in the same order as dart-sass (`_roundWithStep`).
    // The result is NaN if both are infinite, if the step is zero or if
    // any of both is NaN (the infinite step case below compares with
    // the value, which would otherwise turn NaN into a signed zero).
    if ((std::isinf(value_) && std::isinf(step->value_)) ||
      step->value_ == 0 || std::isnan(value_) || std::isnan(step->value_)) {
      return NANR;
    }
    // Infinite numbers stay as they are
    if (std::isinf(value_)) {
      return value_;
    }
    // Special case when step is infinite
    if (std::isinf(step->value_))
    {
      if (value_ == 0) {
        return value_;
      }
      if (strategy == Round::RNDSTRAT::UP) {
        return value_ > 0 ? INFNR : -0.0;
      }
      if (strategy == Round::RNDSTRAT::DOWN) {
        return value_ < 0 ? -INFNR : 0.0;
      }
      // Nearest and to-zero
      return value_ > 0 ? 0.0 : -0.0;
    }
    // Convert step number into our units
    double steps = step->value_ *
      step->getUnitConversionFactor(this);
    // Do the actual rounding by strategy
    switch (strategy) {
    case Round::RNDSTRAT::NEAREST: {
      return sass::round(value_ / steps) * steps;
    }
    case Round::RNDSTRAT::UP: {
      return ((step->value_ < 0
        ? std::floor(value_ / steps)
        : std::ceil(value_ / steps)
        ) + 0.0) * steps;
    }
    case Round::RNDSTRAT::DOWN: {
      return ((step->value_ < 0
        ? std::ceil(value_ / steps)
        : std::floor(value_ / steps)
        ) + 0.0) * steps;
    }
    case Round::RNDSTRAT::TO_ZERO: {
      return ((value_ < 0
        ? std::ceil(value_ / steps)
        : std::floor(value_ / steps)
        ) + 0.0) * steps;
    }
    // OTHER represents a name that did not match a rounding strategy.
    case Round::RNDSTRAT::OTHER:
    default:
      throw "Invalid rounding strategy";
    }
  }

  Number* Number::coerce(Logger& logger, Number& lhs)
  {
    if (this->Units::operator==(lhs)) return this;
    double factor = getUnitConversionFactor(lhs);
    if (factor == 0.0) throw Exception::UnitMismatch(logger, lhs, *this);
    return SASS_MEMORY_NEW(Number, pstate(), value() * factor, lhs);
  }

  // ToDo: replace coerceToDeg/Rad
  double Number::coerceToUnit(Logger& logger, const Units& units, const sass::string& vname) const
  {
    if (double factor = getUnitConversionFactor(units)) {
      return value() * factor;
    }
    CallStackFrame csf(logger, pstate());
    throw Exception::RuntimeException(logger, "$" + vname +
      ": Expected " + inspect() + " to have an angle unit (deg, grad, rad, turn).");
  }

  double Number::factorToUnits(const Units& units) const
  {
    if (this->Units::operator==(units)) return 1;
    return getUnitConversionFactor(units);
  }

  /////////////////////////////////////////////////////////////////////////
  // Implement delayed value fetcher
  /////////////////////////////////////////////////////////////////////////

  // The original value may not be returned
  // Therefore make sure original is collected
  Value* Number::withoutSlash()
  {
    if (!hasAsSlash()) return this;
    // we are the only holder of this item
    // therefore should be safe to alter it
    if (this->refcount <= 1) {
      lhsAsSlash_.clear();
      rhsAsSlash_.clear();
      return this;
    }
    // Otherwise we need to make a copy first
    return SASS_MEMORY_RESECT(this);
  }

  Number* Number::withoutSlash5()
  {
    if (!hasAsSlash()) return this;
    // we are the only holder of this item
    // therefore should be safe to alter it
    if (this->refcount <= 1) {
      lhsAsSlash_.clear();
      rhsAsSlash_.clear();
      return this;
    }
    // Otherwise we need to make a copy first
    return SASS_MEMORY_RESECT(this);
  }

  sass::string Number::recommendation() const
  {
    if (hasAsSlash()) {
      sass::string text("math.div(");
      text += lhsAsSlash_->recommendation();
      text += ", ";
      text += rhsAsSlash_->recommendation();
      text += ")";
      return text;
    }
    return inspect();
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  Boolean::Boolean(
    const SourceSpan& pstate,
    bool value) :
    Value(pstate),
    value_(value)
  {}

  Boolean::Boolean(
    const Boolean* ptr) :
    Value(ptr),
    value_(ptr->value_)
  {}

  /////////////////////////////////////////////////////////////////////////

  bool Boolean::operator==(const Value& rhs) const
  {
    if (auto right = rhs.isaBoolean()) {
      return *this == *right;
    }
    return false;
  }

  bool Boolean::operator==(const Boolean& rhs) const
  {
    return value() == rhs.value();
  }

  size_t Boolean::hash() const
  {
    if (hash_ == 0) {
      hash_ = hash_bool(value_);
    }
    return hash_;
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Value constructor
  String::String(
    const SourceSpan& pstate,
    const char* value,
    bool hasQuotes) :
    Value(pstate),
    value_(value),
    hasQuotes_(hasQuotes)
  {}

  String::String(
    const SourceSpan& pstate,
    sass::string&& value,
    bool hasQuotes) :
    Value(pstate),
    value_(std::move(value)),
    hasQuotes_(hasQuotes)
  {}

  String::String(
    const SourceSpan& pstate,
    const sass::string& value,
    bool hasQuotes) :
    Value(pstate),
    value_(value),
    hasQuotes_(hasQuotes)
  {}

  String::String(const String* ptr) :
    Value(ptr),
    value_(ptr->value_),
    hasQuotes_(ptr->hasQuotes_)
  {}

  AstNode* String::simplify(Logger& logger) {
    if (hasQuotes_ == false) return this;
    CallStackFrame csf(logger, pstate_);
    throw Exception::SassScriptException(logger, pstate_,
      "Quoted string " + toString() + " can't be used in a calculation.");
  }

  /////////////////////////////////////////////////////////////////////////

  bool String::operator==(const Value& rhs) const
  {
    if (auto right = rhs.isaString()) {
      return *this == *right;
    }
    return false;
  }

  bool String::operator==(const String& rhs) const
  {
    return value() == rhs.value();
  }

  bool String::isSpecialNumber(bool withNoneKwd) const
  {
    if (hasQuotes()) return false;
    // We may allow the special none keyword for color channels
    if (withNoneKwd && StringUtils::equalsIgnoreCase(value(), "none", 4)) return true;
    // if (value().size() < 6) return false;
    return StringUtils::startsWithIgnoreCase(value(), "calc(", 5)
        || StringUtils::startsWithIgnoreCase(value(), "var(", 4)
        || StringUtils::startsWithIgnoreCase(value(), "env(", 4)
        || StringUtils::startsWithIgnoreCase(value(), "min(", 4)
        || StringUtils::startsWithIgnoreCase(value(), "max(", 4)
        || StringUtils::startsWithIgnoreCase(value(), "attr(", 5)
        || StringUtils::startsWithIgnoreCase(value(), "clamp(", 6)
        // Like dart-sass, the CSS `if()` may produce a number too
        || StringUtils::startsWithIgnoreCase(value(), "if(", 3);
  }

  // Like dart-sass `isSpecialVariable`: whether this is an unquoted `var()`,
  // `attr()` or `if()` (special values that may expand to multiple values).
  bool String::isVar() const
  {
    if (hasQuotes_ || value_.size() < 6) return false;
    return StringUtils::startsWithIgnoreCase(value_, "var(", 4)
      || StringUtils::startsWithIgnoreCase(value_, "attr(", 5)
      || StringUtils::startsWithIgnoreCase(value_, "if(", 3);
  }

  size_t String::hash() const
  {
    if (hash_ == 0) {
      hash_ = hash_string(value_);
    }
    return hash_;
  }

  /////////////////////////////////////////////////////////////////////////

  const String* String::assertUnquoted(Logger& logger, const sass::string& name) const
  {
    if (hasQuotes_ == false) return this;
    logger.callStack.push_back(pstate());
    throw Exception::SassScriptException(logger, name,
      "Expected " + inspect() + " to be an unquoted string.");
  }

  const Value* String::assertColorChannel(Logger& logger,
    const sass::string& channel, const sass::string& name) const
  {
    if (isSpecialNumber(true)) return this;
    // Base will always throw and never returns
    return Value::assertColorChannel(logger, channel, name);
  }

  const String* String::assertQuoted(Logger& logger, const sass::string& name) const
  {
    if (hasQuotes_ == true) return this;
    logger.callStack.push_back(pstate());
    throw Exception::SassScriptException(logger, name,
      "Expected " + toString() + " to be a quoted string.");
  }

  Value* String::plus(const Value* other, Logger& logger, const SourceSpan& pstate) const
  {
    if (const String* str = other->isaString()) {
      sass::string text(value() + str->value());
      return SASS_MEMORY_NEW(String,
        pstate, std::move(text), hasQuotes());
    }
    sass::string text(value() + other->toCss());
    return SASS_MEMORY_NEW(String,
      pstate, std::move(text), hasQuotes());
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  Map::Map(
    const SourceSpan& pstate,
    Hashed::ordered_map_type&& move) :
    Value(pstate),
    Hashed(std::move(move))
  {}

  Map::Map(const Map* ptr) :
    Value(ptr),
    Hashed(*ptr)
  {}

  /////////////////////////////////////////////////////////////////////////

  // Maps are equal if they have the same items
  // at the same key, order is not important.
  bool Map::operator==(const Value& rhs) const
  {
    if (const Map* right = rhs.isaMap()) {
      return *this == *right;
    }
    if (const List* right = rhs.isaList()) {
      return right->empty() && empty();
    }
    return false;
  }

  // Maps are equal if they have the same items
  // at the same key, order is not important.
  bool Map::operator==(const Map& rhs) const
  {
    VALUE_NESTING_GUARD();
    if (size() != rhs.size()) return false;
    for (const auto& kv : elements_) {
      // `at` returns nullptr if key is missing
      // Sass `null` is a `Null` object, never nullptr
      ValueObj rv = rhs.at(kv.first);
      if (rv.isNull()) return false;
      if (!ObjEqualityFn(kv.second, rv)) return false;
    }
    return true;
  }

  // Empty maps are equal to any empty list (like dart-sass, regardless of
  // the separator or brackets), so they must all have the same hash.
  static size_t emptyCollectionHash()
  {
    size_t hash = 0;
    hash_start(hash, typeid(List).hash_code());
    return hash;
  }

  size_t Map::hash() const
  {
    if (empty()) return emptyCollectionHash();
    if (Hashed<ValueObj, ValueObj>::hash_ == 0) {
      VALUE_NESTING_GUARD();
      // Only cache the complete hash (children may throw)
      size_t hash = 0;
      hash_start(hash, typeid(Map).hash_code());
      hash_combine(hash, Hashed<ValueObj, ValueObj>::hash());
      Value::hash_ = hash;
    }
    return Value::hash_;
  }

  /////////////////////////////////////////////////////////////////////////

  // Search the position of the given value
  size_t Map::indexOf(Value* value)
  {
    if (List* list = value->isaList()) {
      if (list->size() == 2) {
        Value* key = list->get(0);
        Value* val = list->get(1);
        size_t idx = 0;
        for (const auto& kv : elements_) {
          if (*kv.first == *key) {
            if (*kv.second == *val) {
              return idx;
            }
          }
          ++idx;
        }
      }
    }
    return NPOS;
  }

  // Return list with two items (key and value)
  Value* Map::getPairAsList(size_t idx)
  {
    if (idx >= elements_.size()) throw std::out_of_range("Map index out of range");
    auto kv = elements_.begin() + static_cast<ordered_map_type::difference_type>(idx);
    // ToDo: really can't re-use memory?
#if 0
    if (itpair->size() == 2) {
      itpair->set(0, kv->first);
      itpair->set(1, kv->second);
    }
    else {
#endif
      itpair = SASS_MEMORY_NEW(
        List, pstate(),
        { kv->first, kv->second },
        SASS_SPACE);
#if 0
    }
#endif
    return itpair.detach();
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  List::List(
    const SourceSpan& pstate,
    const ValueVector& values,
    SassSeparator separator,
    bool hasBrackets) :
    Value(pstate),
    Vectorized(values),
    separator_(separator),
    hasBrackets_(hasBrackets)
  {}

  List::List(const SourceSpan& pstate,
    ValueVector&& values,
    SassSeparator separator,
    bool hasBrackets) :
    Value(pstate),
    Vectorized(std::move(values)),
    separator_(separator),
    hasBrackets_(hasBrackets)
  {}

  List::List(
    const List* ptr) :
    Value(ptr),
    Vectorized(ptr),
    separator_(ptr->separator_),
    hasBrackets_(ptr->hasBrackets_)
  {}

  ValueVector List::asList()
  {
    return elements_;
  }

  /////////////////////////////////////////////////////////////////////////

  bool List::operator==(const Value& rhs) const
  {
    if (const List* right = rhs.isaList()) {
      return *this == *right;
    }
    if (const Map* right = rhs.isaMap()) {
      return empty() && right->empty();
    }
    return false;
  }

  // Check if value would render empty
  bool List::isBlank() const
  {
    if (hasBrackets_) return false;
    VALUE_NESTING_GUARD();
    for (const Value* value : elements()) {
      if (!value->isBlank()) return false;
    }
    return true;
  }

  bool List::operator==(const List& rhs) const
  {
    VALUE_NESTING_GUARD();
    if (size() != rhs.size()) return false;
    if (separator() != rhs.separator()) return false;
    if (hasBrackets() != rhs.hasBrackets()) return false;
    for (size_t i = 0, L = size(); i < L; ++i) {
      const auto& rv = rhs.get(i);
      const auto& lv = this->get(i);
      if (!lv && rv) return false;
      else if (!rv && lv) return false;
      else if (!(*lv == *rv)) return false;
    }
    return true;
  }

  size_t List::hash() const
  {
    // See Map::hash (empty lists equal an empty map)
    if (empty()) return emptyCollectionHash();
    if (Value::hash_ == 0 || Vectorized<Value>::hash_ == 0) {
      VALUE_NESTING_GUARD();
      // Only cache the complete hash (children may throw)
      size_t hash = 0;
      hash_start(hash, typeid(List).hash_code());
      hash_combine(hash, Vectorized<Value>::hash());
      hash_combine(hash, separator());
      hash_combine(hash, hasBrackets());
      Value::hash_ = hash;
    }
    return Value::hash_;
  }

  /////////////////////////////////////////////////////////////////////////

  Map* List::assertMap(Logger& logger, const sass::string& name)
  {
    if (!empty()) { return Value::assertMap(logger, name); }
    else { return SASS_MEMORY_NEW(Map, pstate()); }
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  ArgumentList::ArgumentList(
    const SourceSpan& pstate,
    SassSeparator separator,
    const ValueVector& values,
    ValueFlatMap* keywords) :
    List(pstate,
      values,
      separator,
      false),
    _keywords(keywords),
    _wereKeywordsAccessed(false)
  {}

  ArgumentList::ArgumentList(
    const SourceSpan& pstate,
    SassSeparator separator,
    ValueVector&& values,
    ValueFlatMap* keywords) :
    List(pstate,
      std::move(values),
      separator,
      false),
    _keywords(keywords),
    _wereKeywordsAccessed(false)
  {}

  ArgumentList::ArgumentList(
    const ArgumentList* ptr) :
    List(ptr),
    _keywords(ptr->_keywords),
    _wereKeywordsAccessed(ptr->_wereKeywordsAccessed)
  {}

  /////////////////////////////////////////////////////////////////////////

  /////////////////////////////////////////////////////////////////////////

  // Convert native string keys to sass strings
  Map* ArgumentList::keywordsAsSassMap() const
  {
    Map* map = SASS_MEMORY_NEW(Map, pstate());
    if (_keywords) for (const auto& kv : *_keywords) {
      String* keystr = SASS_MEMORY_NEW(
        String, kv.second->pstate(),
        sass::string(kv.first.orig()));
      map->insert(keystr, kv.second);
    }
    return map;
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  Function::Function(
    const SourceSpan& pstate,
    CallableObj callable,
    bool global) :
    Value(pstate),
    callable_(std::move(callable)),
    global_(global)
  {}

  Function::Function(
    const SourceSpan& pstate,
    const sass::string& cssName) :
    Value(pstate),
    cssName_(cssName),
    global_(false)
  {}

  Function::Function(const Function* ptr) :
    Value(ptr),
    cssName_(ptr->cssName_),
    callable_(ptr->callable_),
    global_(ptr->global_)
  {}

  /////////////////////////////////////////////////////////////////////////

  bool Function::operator==(const Value& rhs) const
  {
    if (const Function* fn = rhs.isaFunction()) {
      return *this == *fn;
    }
    return false;
  }

  bool Function::operator==(const Function& rhs) const
  {
    return ObjEqualityFn(callable_, rhs.callable());
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  CalcOperation::CalcOperation(
    const SourceSpan& pstate,
    const SassOperator op,
    AstNode* left,
    AstNode* right) :
    Value(pstate),
    op_(op),
    left_(left),
    right_(right)
  {}

  CalcOperation::CalcOperation(
    const CalcOperation * ptr) :
    Value(ptr),
    op_(ptr->op()),
    left_(ptr->left()),
    right_(ptr->right())
  {
  }

  // Must be consistent with operator== (operator and operands)
  size_t CalcOperation::hash() const
  {
    VALUE_NESTING_GUARD();
    size_t hash = 0;
    hash_start(hash, typeid(CalcOperation).hash_code());
    hash_combine(hash, size_t(op_));
    hash_combine(hash, calcArgHash(left_));
    hash_combine(hash, calcArgHash(right_));
    return hash;
  }

  // Equal if same operator and equal operands (dart-sass semantics)
  bool CalcOperation::operator==(const Value& rhs) const
  {
    if (this == &rhs) return true;
    const CalcOperation* other = rhs.isaCalcOperation();
    if (other == nullptr) return false;
    if (op_ != other->op_) return false;
    VALUE_NESTING_GUARD();
    return calcArgEquals(left_, other->left_) &&
      calcArgEquals(right_, other->right_);
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  Mixin::Mixin(
    const SourceSpan& pstate,
    Callable* callable) :
    Value(pstate),
    callable_(callable)
  {}

  Mixin::Mixin(
    const Mixin * ptr) :
    Value(ptr),
    callable_(ptr->callable())
  {}

  size_t Mixin::hash() const
  {
    return callable_->hash();
  }

  bool Mixin::operator==(const Value& rhs) const
  {
    if (const Mixin* mixin = rhs.isaMixin()) {
      return *this == *mixin;
    }
    return false;
  }

  bool Mixin::operator==(const Mixin& rhs) const
  {
    return ObjEqualityFn(callable_, rhs.callable());
  }
  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  ModuleRef::ModuleRef(
    const SourceSpan& pstate,
    EnvRefs* refs,
    Stylesheet* sheet,
    Module* module) :
    Value(pstate),
    refs_(refs),
    sheet_(sheet),
    module_(module)
  {}

  ModuleRef::ModuleRef(
    const ModuleRef* ptr) :
    Value(ptr),
    refs_(ptr->refs_),
    sheet_(ptr->sheet_),
    module_(ptr->module_)
  {}

  size_t ModuleRef::hash() const
  {
    return std::hash<const void*>()(refs_);
  }

  // Two references are equal if they reference the same module
  bool ModuleRef::operator==(const Value& rhs) const
  {
    if (const ModuleRef* other = rhs.isaModuleRef()) {
      return refs_ == other->refs_;
    }
    return false;
  }

  Value* ModuleRef::plus(const Value* other, Logger& logger, const SourceSpan& pstate) const
  {
    throw Exception::UndefinedOperation(
      logger, pstate, this, other, "+");
  }

  Value* ModuleRef::minus(const Value* other, Logger& logger, const SourceSpan& pstate) const
  {
    throw Exception::UndefinedOperation(
      logger, pstate, this, other, "-");
  }

  Value* ModuleRef::dividedBy(const Value* other, Logger& logger, const SourceSpan& pstate) const
  {
    throw Exception::UndefinedOperation(
      logger, pstate, this, other, "/");
  }

  Value* ModuleRef::unaryPlus(Logger& logger, const SourceSpan& pstate) const
  {
    throw Exception::UndefinedOperation(
      logger, pstate, this, "+");
  }

  // Like dart-sass, the operand is wrapped in parentheses
  Value* ModuleRef::unaryMinus(Logger& logger, const SourceSpan& pstate) const
  {
    throw Exception::UndefinedOperation(
      logger, pstate, this, "-(", ")");
  }

  Value* ModuleRef::unaryDivide(Logger& logger, const SourceSpan& pstate) const
  {
    throw Exception::UndefinedOperation(
      logger, pstate, this, "/");
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

}
