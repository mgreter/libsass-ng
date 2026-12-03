#include "../src/compiler.hpp"
#include "../src/eval.hpp"
#include "../src/modules.hpp"
#include "../src/ast_values.hpp"
#include "../src/ast_expressions.hpp"
#include "../src/fn_meta.hpp"

#include <cassert>
#include <cstring>

using namespace Sass;

static size_t mixin_calls = 0;

static Value* return_null(FN_PROTOTYPE)
{
  ++mixin_calls;
  return SASS_MEMORY_NEW(Null, pstate);
}

static SassValue* external_null(SassValue*, SassCompiler*, void*)
{
  return sass_make_null();
}

static BuiltInCallable* find_meta(Compiler& compiler, const char* name)
{
  const EnvRef index = compiler.varRoot.findFnIdx(EnvKey(name), "");
  assert(index.isValid());
  BuiltInCallable* callable = compiler.varRoot.getFunction(index)->isaBuiltInCallable();
  assert(callable);
  return callable;
}

static Value* invoke(BuiltInCallable* callable, const ValueVector& args,
                     Compiler& compiler, Eval& eval)
{
  return callable->function().second(SourceSpan(), args, compiler, eval, false);
}

int main()
{
  TEST_BEGIN();
  Compiler compiler;
  Functions::Meta::registerFunctions(compiler);
  Eval eval(compiler, compiler);
  SourceSpan span;

  TEST_CASE("accepts-content distinguishes internal and external mixins", [&] {
    BuiltInCallable* accepts = find_meta(compiler, "accepts-content");
    const uint32_t function_index = compiler.createBuiltInFunction(
      EnvKey("external-prototype"), "", return_null);
    CallableObj prototype = compiler.varRoot.getFunction(
      EnvRef(compiler.varRoot.idxs, function_index));
    BuiltInCallable* builtin = prototype->isaBuiltInCallable();
    assert(builtin);
    CallableObj external = SASS_MEMORY_NEW(ExternalCallable,
      EnvKey("external-mixin"), builtin->function().first.ptr(), external_null);
    ValueObj mixin = SASS_MEMORY_NEW(Mixin, span, external.ptr());
    ValueObj result = invoke(accepts, {mixin}, compiler, eval);
    assert(result->isaBoolean() && !result->isTruthy());

    ValueObj empty_mixin = SASS_MEMORY_NEW(Mixin, span, nullptr);
    bool missing_callable = false;
    try {
      result = invoke(accepts, {empty_mixin}, compiler, eval);
    } catch (const Exception::RuntimeException& error) {
      missing_callable = std::strcmp(error.what(), "Mixin has no callable associated.") == 0;
    }
    assert(missing_callable);
    CallableObj incomplete_external = SASS_MEMORY_NEW(ExternalCallable,
      EnvKey("missing-signature"), nullptr, external_null);
    ValueObj incomplete_mixin = SASS_MEMORY_NEW(Mixin, span, incomplete_external.ptr());
    bool missing_signature = false;
    try {
      result = invoke(accepts, {incomplete_mixin}, compiler, eval);
    } catch (const Exception::RuntimeException& error) {
      missing_signature = std::strcmp(error.what(), "Mixin33 has no callable associated.") == 0;
    }
    assert(missing_signature);
  });
  TEST_CASE("apply rejects non-Sass mixin callables", [&] {
    const uint32_t function_index = compiler.createBuiltInFunction(
      EnvKey("external-prototype"), "", return_null);
    CallableObj prototype = compiler.varRoot.getFunction(
      EnvRef(compiler.varRoot.idxs, function_index));
    BuiltInCallable* builtin = prototype->isaBuiltInCallable();
    assert(builtin);
    CallableObj external = SASS_MEMORY_NEW(ExternalCallable,
      EnvKey("external-mixin"), builtin->function().first.ptr(), external_null);
    ValueObj mixin = SASS_MEMORY_NEW(Mixin, span, external.ptr());
    const uint32_t mixin_index = compiler.createBuiltInMixin(
      EnvKey("test-mixin"), "", return_null);
    CallableObj internal_mixin = compiler.varRoot.getMixin(
      EnvRef(compiler.varRoot.idxs, mixin_index));
    ValueObj internal_value = SASS_MEMORY_NEW(Mixin, span, internal_mixin.ptr());
    ValueObj arguments = SASS_MEMORY_NEW(ArgumentList, span, SASS_COMMA, ValueVector{});
    BuiltInMod* meta = compiler.modules64.find(EnvKey("meta"))->second;
    const uint32_t apply_index = meta->idxs->mixIdxs.find(EnvKey("apply"))->second;
    BuiltInCallable* apply = compiler.varRoot.getMixin(
      EnvRef(meta->idxs, apply_index))->isaBuiltInCallable();
    assert(apply);
    ValueObj result = invoke(apply, {internal_value, arguments}, compiler, eval);
    assert(result->isaBoolean() && !result->isTruthy());
    assert(mixin_calls == 1);
    result = invoke(apply, {mixin, arguments}, compiler, eval);
    assert(result->isaBoolean() && !result->isTruthy());
    assert(mixin_calls == 1);
  });
  TEST_CASE("calc-args converts calculation expressions to strings", [&] {
    BuiltInCallable* calc_args = find_meta(compiler, "calc-args");
    ValueObj number = SASS_MEMORY_NEW(Number, span, 12, "px");
    AstNodeObj expression = SASS_MEMORY_NEW(ValueExpression, span, number.ptr());
    ValueObj calculation = SASS_MEMORY_NEW(Calculation, span, "calc",
      sass::vector<AstNodeObj>{expression});
    ValueObj result = invoke(calc_args, {calculation}, compiler, eval);
    assert(result->isaList() && result->lengthAsList() == 1);
    Value* argument = result->isaList()->at(0);
    assert(argument->isaString() && !argument->isaString()->hasQuotes());
    assert(argument->isaString()->value() == "12px");
  });
  return TEST_END();
}
