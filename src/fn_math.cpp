/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#include "fn_math.hpp"

#include <cmath>
#include "compiler.hpp"
#include "exceptions.hpp"
#include "ast_values.hpp"
#include "calculation.hpp"

namespace Sass {

  namespace Functions {

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

    namespace Math {

      /*******************************************************************/

      double coerceToRad(Number* number, Logger& compiler, const sass::string& vname) {
          if (double factor = number->getUnitConversionFactor(unit_rad)) {
            return number->value() * factor;
          }
          CallStackFrame csf(compiler, number->pstate());
          throw Exception::RuntimeException(compiler, "$" + vname +
            ": Expected " + number->inspect() + " to have an angle unit (deg, grad, rad, turn).");
      }

      /*******************************************************************/

      static BUILT_IN_FN(round)
      {
        Number* number = arguments[0]->assertNumber(compiler, Strings::number);
        return SASS_MEMORY_NEW(Number, pstate,
          sass::round(number->value()),
          number->unit());
      }

      /*******************************************************************/

      static BUILT_IN_FN(ceil)
      {
        Number* number = arguments[0]->assertNumber(compiler, Strings::number);
        return SASS_MEMORY_NEW(Number, pstate,
          std::ceil(number->value()) + 0.0,
          number->unit());
      }
      // Like dart-sass `convertValueToMatch`, throws if [number] can't be
      // converted to the units of [other], naming both arguments in the
      // error (e.g. "$number: 1px and $min: 1deg have incompatible units.").
      static void assertConvertible(Compiler& compiler,
        const Number* number, const char* name,
        const Number* other, const char* otherName)
      {
        bool mismatch = number->hasUnits() != other->hasUnits();
        if (!mismatch && number->hasUnits() &&
          number->getUnitConversionFactor(other) == 0.0) mismatch = true;
        if (!mismatch) return;
        throw Exception::RuntimeException(compiler,
          sass::string("$") + name + ": " + number->inspect() + " and $" +
          otherName + ": " + other->inspect() + " have incompatible units" +
          (number->hasUnits() && other->hasUnits() ? "" :
            " (one has units and the other doesn't)") + ".");
      }

      static BUILT_IN_FN(fnClamp)
      {
        Number* min = arguments[0]->assertNumber(compiler, "min");
        Number* number = arguments[1]->assertNumber(compiler, Strings::number);
        Number* max = arguments[2]->assertNumber(compiler, "max");
        assertConvertible(compiler, number, "number", min, "min");
        assertConvertible(compiler, max, "max", min, "min");
        if (min->greaterThanOrEquals(max, compiler, pstate)) return min;
        if (min->greaterThanOrEquals(number, compiler, pstate)) return min;
        if (number->greaterThanOrEquals(max, compiler, pstate)) return max;
        return number;
      }


      /*******************************************************************/

      static BUILT_IN_FN(floor)
      {
        Number* number = arguments[0]->assertNumber(compiler, Strings::number);
        return SASS_MEMORY_NEW(Number, pstate,
          std::floor(number->value()) + 0.0,
          number->unit());
      }

      /*******************************************************************/

      static BUILT_IN_FN(abs)
      {
        Number* number = arguments[0]->assertNumber(compiler, Strings::number);
        // Like dart-sass, both deprecations only apply to the global function
        if (global && !number->hasUnit("%")) {
          compiler.warnForGlobalBuiltIn(pstate, "math.abs");
        }
        else if (global) {
          compiler.addDeprecation(number->pstate(),
            Logger::WARN_ABS_PERCENT, [number]() {
              return "Passing percentage units to the global abs() function is deprecated.\n"
                "In the future, this will emit a CSS abs() function to be resolved by the browser.\n"
                "To preserve current behavior: math.abs(" + number->inspect() + ")\n"
                "To emit a CSS abs() now: abs(#{" + number->inspect() + "})\n"
                "More info: https://sass-lang.com/d/abs-percent";
            });
        }
        return SASS_MEMORY_NEW(Number, pstate,
          std::abs(number->value()),
          number->unit());
      }

      static BUILT_IN_FN(fnHypot)
      {
        sass::vector<Number*> numbers;
        for (Value* value : arguments[0]->start()) {
          numbers.push_back(value->assertNumber(compiler, ""));
        }

        if (numbers.empty()) {
          throw Exception::RuntimeException(compiler,
            "At least one argument must be passed.");
        }

        // const auto& numeratorUnits = numbers[0]->numerators;
        // const auto& denominatorUnits = numbers[0]->denominators;
        auto subtotal = 0.0;
        for (size_t i = 0; i < numbers.size(); i++) {
          auto& number = numbers[i];
          // Use the same one-based element names as dart-sass so conversion
          // errors identify the corresponding `numbers[n]` argument. Build the
          // name with sass::sstream because sass::string may use a custom
          // allocator, which is not compatible with std::to_string's result.
          sass::sstream nameStream;
          nameStream << "numbers[" << (i + 1) << "]";
          sass::string name = nameStream.str();
          assertConvertible(compiler, number, name.c_str(), numbers[0], "numbers[1]");
          double factor = number->getUnitConversionFactor(numbers[0]);
          subtotal += sass::pow(number->value() * factor, 2.0);
        }

        return SASS_MEMORY_NEW(Number, pstate,
          std::sqrt(subtotal), numbers[0]);

      }

      static BUILT_IN_FN(fnSign)
      {
        auto number = arguments[0]->assertNumber(compiler, Strings::number);
        number->assertNumberStrictWithoutUnit(compiler, Strings::number);

        // Same rules as the CSS `sign()` calculation (`calc_sign`):
        // -1 or 1, while 0, -0 and NaN are returned unchanged. It used
        // to return the string "0.0" or "-0.0" for every input.
        return SASS_MEMORY_NEW(Number, pstate, number->sign());
      }

      static BUILT_IN_FN(fnLog)
      {
        auto number = arguments[0]->assertNumber(compiler, Strings::number);
        number->assertNumberStrictWithoutUnit(compiler, Strings::number);

        if (arguments[1]->isNull()) {
          return SASS_MEMORY_NEW(Number,
            pstate, std::log(number->value()));
        }

        auto base = arguments[1]->assertNumber(compiler, "base");
        base->assertNumberStrictWithoutUnit(compiler, "base");

        return SASS_MEMORY_NEW(Number, pstate,
          std::log(number->value()) / std::log(base->value()));
      }

      static BUILT_IN_FN(fnDiv)
      {
        Number* number1 = arguments[0]->isaNumber();
        Number* number2 = arguments[1]->isaNumber();

        if (number1 == nullptr) {
          // CallStackFrame csf(compiler, arguments[0]->pstate());
          compiler.addWarning(arguments[0]->pstate(), Logger::WARN_MATH_DIV, []() {
            return "math.div() will only support number arguments in a future release.\n"
              "Use list.slash() instead for a slash separator.";
          });
          // compiler.addWarning();
         }
        else if (number2 == nullptr) {
          compiler.addWarning(arguments[1]->pstate(), Logger::WARN_MATH_DIV, []() {
            return "math.div() will only support number arguments in a future release.\n"
              "Use list.slash() instead for a slash separator.";
          });
        }

        return arguments[0]->dividedBy(arguments[1], compiler, pstate);

      }

      static BUILT_IN_FN(fnPow)
      {
        Number* base = arguments[0]->assertNumber(compiler, Strings::base);
        Number* exponent = arguments[1]->assertNumber(compiler, Strings::exponent);
        base->assertNumberStrictWithoutUnit(compiler, Strings::base);
        exponent->assertNumberStrictWithoutUnit(compiler, Strings::exponent);
        // Exponentiating certain real numbers leads to special behaviors. Ensure
        // that these behaviors are consistent for numbers within the precision limit.
        return SASS_MEMORY_NEW(Number, pstate, sass::pow(base->value(), exponent->value()));
      }

      static BUILT_IN_FN(fnSqrt)
      {
        Number* number = arguments[0]->assertNumber(compiler, Strings::number);
        number->assertNumberStrictWithoutUnit(compiler, Strings::number);
        return SASS_MEMORY_NEW(Number, pstate, std::sqrt(number->value()));
      }
      

      /*******************************************************************/

      // Like dart-sass, `math.max()` compares plain numbers (it never
      // returns a calculation, so e.g. `1px` and `2em` are incompatible).
      static BUILT_IN_FN(max)
      {
        Number* max = nullptr;
        for (Value* value : arguments[0]->start()) {
          Number* number = value->assertNumber(compiler, str_empty);
          if (max == nullptr || max->lessThan(number, compiler, pstate)) max = number;
        }
        if (max == nullptr) throw Exception::MustHaveArguments(compiler, str_max);
        return max;
      }

      /*******************************************************************/

      // Like dart-sass, `math.min()` compares plain numbers (see `max()`)
      static BUILT_IN_FN(min)
      {
        Number* min = nullptr;
        for (Value* value : arguments[0]->start()) {
          Number* number = value->assertNumber(compiler, str_empty);
          if (min == nullptr || min->greaterThan(number, compiler, pstate)) min = number;
        }
        if (min == nullptr) throw Exception::MustHaveArguments(compiler, str_min);
        return min;
      }

      /*******************************************************************/

      static BUILT_IN_FN(random)
      {
        if (arguments[0]->isNull()) {
          return SASS_MEMORY_NEW(Number, pstate,
            getRandomDouble(0, 1));
        }
        Number* nr = arguments[0]->assertNumber(compiler, "limit");
        int64_t limit = nr->assertInt(compiler, "limit");
        if (limit >= 1) {
          return SASS_MEMORY_NEW(Number, pstate,
            std::floor(getRandomDouble(1, double(limit) + 1)));
        }
        // Report invalid arguments error
        sass::sstream strm;
        strm << "$limit: Must be greater than 0, was " << limit << ".";
        throw Exception::SassScriptException(strm.str(), compiler, pstate);
      }

      /*******************************************************************/

      static BUILT_IN_FN(unit)
      {
        Number* number = arguments[0]->assertNumber(compiler, Strings::number);
        sass::string copy(number->unit());
        return SASS_MEMORY_NEW(String, pstate, std::move(copy), true);
      }

      /*******************************************************************/

      static BUILT_IN_FN(isUnitless)
      {
        Number* number = arguments[0]->assertNumber(compiler, Strings::number);
        return SASS_MEMORY_NEW(Boolean, pstate, !number->hasUnits());
      }

      /*******************************************************************/

      static BUILT_IN_FN(percentage)
      {
        Number* number = arguments[0]->assertNumber(compiler, Strings::number);
        number->assertNumberStrictWithoutUnit(compiler, Strings::number);
        return SASS_MEMORY_NEW(Number, pstate,
          number->value() * 100, "%");
      }

      /*******************************************************************/

      static BUILT_IN_FN(compatible)
      {
        Number* n1 = arguments[0]->assertNumber(compiler, "number1");
        Number* n2 = arguments[1]->assertNumber(compiler, "number2");
        if (n1->isUnitless() || n2->isUnitless()) {
          return SASS_MEMORY_NEW(Boolean, pstate, true);
        }
        // Normalize copies of the units into main units. Normalizing the
        // numbers themselves would modify the caller's values (e.g. a
        // variable `$a: 1in` became `96px` after the call).
        Units lhs_unit(*n1), rhs_unit(*n2);
        lhs_unit.normalize(); rhs_unit.normalize();
        bool is_comparable = (lhs_unit == rhs_unit);
        return SASS_MEMORY_NEW(Boolean, pstate, is_comparable);
      }

      /*******************************************************************/

      static BUILT_IN_FN(fnCos)
      {
        Number* number = arguments[0]->assertNumber(compiler, Strings::number);
        return SASS_MEMORY_NEW(Number, pstate, std::cos(number
          ->coerceToUnit(compiler, unit_rad, Strings::number)));
      }

      /*******************************************************************/

      static BUILT_IN_FN(fnSin)
      {
        Number* number = arguments[0]->assertNumber(compiler, Strings::number);
        return SASS_MEMORY_NEW(Number, pstate, std::sin(number
          ->coerceToUnit(compiler, unit_rad, Strings::number)));
      }

      /*******************************************************************/

      static BUILT_IN_FN(fnTan)
      {
        Number* number = arguments[0]->assertNumber(compiler, Strings::number);
        return SASS_MEMORY_NEW(Number, pstate, std::tan(number
          ->coerceToUnit(compiler, unit_rad, Strings::number)));
      }

      /*******************************************************************/

      static BUILT_IN_FN(fnACos)
      {
        Number* number = arguments[0]->assertNumber(compiler, Strings::number);
        number->assertNumberStrictWithoutUnit(compiler, Strings::number);
        return SASS_MEMORY_NEW(Number, pstate,
          std::acos(number->value()) * 180.0 / PI,
          unit_deg); // Force number to have degrees
      }

      /*******************************************************************/

      static BUILT_IN_FN(fnASin)
      {
        Number* number = arguments[0]->assertNumber(compiler, Strings::number);
        number->assertNumberStrictWithoutUnit(compiler, Strings::number);
        return SASS_MEMORY_NEW(Number, pstate,
          std::asin(number->value()) * 180.0 / PI,
          unit_deg);
      }

      /*******************************************************************/

      static BUILT_IN_FN(fnATan)
      {
        Number* number = arguments[0]->assertNumber(compiler, Strings::number);
        number->assertNumberStrictWithoutUnit(compiler, Strings::number);
        return SASS_MEMORY_NEW(Number, pstate,
          std::atan(number->value()) * 180.0 / PI,
          unit_deg);
      }

      /*******************************************************************/

      static BUILT_IN_FN(fnATan2)
      {
        Number* y = arguments[0]->assertNumber(compiler, "y");
        Number* x = arguments[1]->assertNumber(compiler, "x");
        assertConvertible(compiler, x, "x", y, "y");
        double factor = x->hasUnits() ? x->getUnitConversionFactor(y) : 1.0;
        double result = std::atan2(y->value(), x->value() * factor) * 180.0 / PI;
        return SASS_MEMORY_NEW(Number, pstate, result, unit_deg);
      }

      /*******************************************************************/

      void registerFunctions(Compiler& ctx)
	    {

        BuiltInMod& module(ctx.createModule("math"));

        module.addVariable(key_e, ctx.createBuiltInVariable(key_e,
          SASS_MEMORY_NEW(Number, SourceSpan::internal32("[sass:math]"),
            2.71828182845904523536028747135266249775724709369995)));
        module.addVariable(key_pi, ctx.createBuiltInVariable(key_pi,
          SASS_MEMORY_NEW(Number, SourceSpan::internal32("[sass:math]"),
            3.14159265358979323846264338327950288419716939937510)));
        module.addVariable(key_tau, ctx.createBuiltInVariable(key_tau,
          SASS_MEMORY_NEW(Number, SourceSpan::internal32("[sass:math]"),
            3.14159265358979323846264338327950288419716939937510 * 2.0)));

        module.addVariable(key_epsilon, ctx.createBuiltInVariable(key_epsilon,
          SASS_MEMORY_NEW(Number, SourceSpan::internal32("[sass:math]"),
            std::numeric_limits<double>().epsilon())));
        module.addVariable(key_min_number, ctx.createBuiltInVariable(key_min_number,
          SASS_MEMORY_NEW(Number, SourceSpan::internal32("[sass:math]"),
            std::numeric_limits<double>().denorm_min())));
        module.addVariable(key_max_number, ctx.createBuiltInVariable(key_max_number,
          SASS_MEMORY_NEW(Number, SourceSpan::internal32("[sass:math]"),
            std::numeric_limits<double>().max())));

        module.addVariable(key_min_safe_integer, ctx.createBuiltInVariable(key_min_safe_integer,
          SASS_MEMORY_NEW(Number, SourceSpan::internal32("[sass:math]"), -9007199254740991)));
        module.addVariable(key_max_safe_integer, ctx.createBuiltInVariable(key_max_safe_integer,
          SASS_MEMORY_NEW(Number, SourceSpan::internal32("[sass:math]"), 9007199254740991)));

        module.addFunction(key_ceil, ctx.registerBuiltInFunction(key_ceil, "$number", ceil));
        module.addFunction(key_clamp, ctx.createBuiltInFunction(key_clamp, "$min, $number, $max", fnClamp));
        module.addFunction(key_floor, ctx.registerBuiltInFunction(key_floor, "$number", floor));

        // Some functions are marked internal32 (for what exactly?)
        module.addFunction(key_max, ctx.registerInternalFunction(key_max, "$numbers...", max));
        module.addFunction(key_min, ctx.registerInternalFunction(key_min, "$numbers...", min));
        module.addFunction(key_round, ctx.registerInternalFunction(key_round, "$number", round));
        module.addFunction(key_abs, ctx.registerInternalFunction(key_abs, "$number", abs));

        module.addFunction(key_hypot, ctx.createBuiltInFunction(key_hypot, "$number...", fnHypot));

        module.addFunction(EnvKey("sign"), ctx.createBuiltInFunction(EnvKey("sign"), "$number", fnSign));

        module.addFunction(key_log, ctx.createBuiltInFunction(key_log, "$number, $base: null", fnLog));
        module.addFunction(key_pow, ctx.createBuiltInFunction(key_pow, "$base, $exponent", fnPow));
        module.addFunction(key_div, ctx.createBuiltInFunction(key_div, "$number1, $number2", fnDiv));
        module.addFunction(key_sqrt, ctx.createBuiltInFunction(key_sqrt, "$number", fnSqrt));
        module.addFunction(key_cos, ctx.createBuiltInFunction(key_cos, "$number", fnCos));
        module.addFunction(key_sin, ctx.createBuiltInFunction(key_sin, "$number", fnSin));
        module.addFunction(key_tan, ctx.createBuiltInFunction(key_tan, "$number", fnTan));
        module.addFunction(key_acos, ctx.createBuiltInFunction(key_acos, "$number", fnACos));
        module.addFunction(key_asin, ctx.createBuiltInFunction(key_asin, "$number", fnASin));
        module.addFunction(key_atan, ctx.createBuiltInFunction(key_atan, "$number", fnATan));
        module.addFunction(key_atan2, ctx.createBuiltInFunction(key_atan2, "$y, $x", fnATan2));
        module.addFunction(key_random, ctx.registerBuiltInFunction(key_random, "$limit: null", random));
        module.addFunction(key_unit, ctx.registerBuiltInFunction(key_unit, "$number", unit));
        module.addFunction(key_percentage, ctx.registerBuiltInFunction(key_percentage, "$number", percentage));
        module.addFunction(key_is_unitless, ctx.registerBuiltInFunction(key_unitless, "$number", isUnitless));
        module.addFunction(key_compatible, ctx.registerBuiltInFunction(key_comparable, "$number1, $number2", compatible));

      }

      /*******************************************************************/

    }

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

  }

}
