#include "../src/ast_selectors.hpp"
#include "../src/ast_values.hpp"
#include "../src/ast_colors.hpp"
#include "../src/environment.hpp"
#include "../src/memory_pool.hpp"
#include "../src/sources.hpp"
#include "../src/cssize.hpp"
#include "../src/logger.hpp"
#include "../src/plugins.hpp"
#include "../src/css_imported.hpp"
#include "../src/exceptions.hpp"
#include "../src/eval.hpp"

#include <cstdlib>
#include <iostream>
#include <type_traits>
#include <unordered_set>

static_assert(!std::is_copy_constructible<Sass::SourceFile>::value, "SourceFile owns its buffers");
static_assert(!std::is_copy_assignable<Sass::SourceFile>::value, "SourceFile owns its buffers");
static_assert(!std::is_move_constructible<Sass::SourceFile>::value, "SourceFile owns its buffers");
static_assert(!std::is_move_assignable<Sass::SourceFile>::value, "SourceFile owns its buffers");
static_assert(!std::is_copy_constructible<Sass::EnvRoot>::value, "EnvRoot owns its scopes");
static_assert(!std::is_copy_assignable<Sass::EnvRoot>::value, "EnvRoot owns its scopes");
static_assert(!std::is_move_constructible<Sass::EnvRoot>::value, "EnvRoot owns its scopes");
static_assert(!std::is_move_assignable<Sass::EnvRoot>::value, "EnvRoot owns its scopes");
#ifdef SASS_CUSTOM_ALLOCATOR
static_assert(!std::is_copy_constructible<Sass::MemoryPool>::value, "MemoryPool owns its arenas");
static_assert(!std::is_copy_assignable<Sass::MemoryPool>::value, "MemoryPool owns its arenas");
static_assert(!std::is_move_constructible<Sass::MemoryPool>::value, "MemoryPool owns its arenas");
static_assert(!std::is_move_assignable<Sass::MemoryPool>::value, "MemoryPool owns its arenas");
#endif
static_assert(std::is_copy_assignable<Sass::Iterator>::value, "Iterator should be copy assignable");
static_assert(std::is_move_assignable<Sass::Iterator>::value, "Iterator should be move assignable");
static_assert(std::is_copy_constructible<Sass::BackTrace>::value, "BackTrace can be copied");
static_assert(std::is_move_constructible<Sass::BackTrace>::value, "BackTrace can be moved");
static_assert(std::is_copy_constructible<Sass::StackTrace>::value, "StackTrace can be copied");
static_assert(std::is_copy_assignable<Sass::StackTrace>::value, "StackTrace can be assigned");
static_assert(std::is_copy_constructible<Sass::ColorChannel>::value, "ColorChannel can be copied");
static_assert(std::is_copy_assignable<Sass::ColorChannel>::value, "ColorChannel can be assigned");
static_assert(std::is_copy_constructible<Sass::ColorSpace>::value, "ColorSpace can be copied");
static_assert(std::is_copy_assignable<Sass::ColorSpace>::value, "ColorSpace can be assigned");
static_assert(std::is_copy_constructible<Sass::Number>::value, "Number construction remains available");
static_assert(!std::is_copy_assignable<Sass::Number>::value, "Number has reference-counted identity");
static_assert(!std::is_copy_assignable<Sass::BackTrace>::value, "BackTrace cannot rebind references");
static_assert(!std::is_move_assignable<Sass::BackTrace>::value, "BackTrace cannot rebind references");
static_assert(std::is_copy_constructible<Sass::EnvRefs>::value, "EnvRefs construction remains available");
static_assert(std::is_move_constructible<Sass::EnvRefs>::value, "EnvRefs move construction remains available");
static_assert(!std::is_copy_assignable<Sass::EnvRefs>::value, "EnvRefs cannot rebind root");
static_assert(!std::is_move_assignable<Sass::EnvRefs>::value, "EnvRefs cannot rebind root");
static_assert(std::is_copy_constructible<Sass::Plugins>::value, "Plugins construction remains available");
static_assert(std::is_move_constructible<Sass::Plugins>::value, "Plugins move construction remains available");
static_assert(!std::is_copy_assignable<Sass::Plugins>::value, "Plugins cannot rebind compiler");
static_assert(!std::is_move_assignable<Sass::Plugins>::value, "Plugins cannot rebind compiler");
static_assert(std::is_copy_constructible<Sass::Exception::DuplicateKeyError>::value, "exceptions remain copy constructible");
static_assert(std::is_move_constructible<Sass::Exception::DuplicateKeyError>::value, "exceptions remain move constructible");
static_assert(!std::is_copy_assignable<Sass::Exception::DuplicateKeyError>::value, "exception references cannot be rebound");
static_assert(!std::is_move_assignable<Sass::Exception::DuplicateKeyError>::value, "exception references cannot be rebound");
static_assert(std::is_copy_constructible<Sass::ImportedCssVisitor>::value, "visitor construction remains available");
static_assert(!std::is_copy_assignable<Sass::ImportedCssVisitor>::value, "visitor context cannot be rebound");
static_assert(!std::is_move_assignable<Sass::ImportedCssVisitor>::value, "visitor context cannot be rebound");
static_assert(std::is_copy_constructible<Sass::InterpolationMethod>::value, "InterpolationMethod can be passed by value");
static_assert(std::is_move_constructible<Sass::InterpolationMethod>::value, "InterpolationMethod can be moved");
static_assert(!std::is_copy_assignable<Sass::InterpolationMethod>::value, "InterpolationMethod cannot rebind its color space");
static_assert(!std::is_move_assignable<Sass::InterpolationMethod>::value, "InterpolationMethod cannot rebind its color space");
static_assert(std::is_copy_constructible<Sass::Color>::value, "Color construction remains available");
static_assert(std::is_move_constructible<Sass::Color>::value, "Color move construction remains available");
static_assert(!std::is_copy_assignable<Sass::Color>::value, "Color has reference-counted identity");
static_assert(!std::is_move_assignable<Sass::Color>::value, "Color has reference-counted identity");
static_assert(std::is_copy_assignable<Sass::Hashed<Sass::ValueObj, Sass::ValueObj>>::value, "Hashed supports copy assignment");
static_assert(std::is_move_assignable<Sass::Hashed<Sass::ValueObj, Sass::ValueObj>>::value, "Hashed supports move assignment");
static_assert(!std::is_copy_assignable<Sass::Map>::value, "Map has reference-counted identity");
static_assert(!std::is_move_assignable<Sass::Map>::value, "Map has reference-counted identity");
static_assert(!std::is_copy_assignable<Sass::Eval>::value, "Eval cannot rebind context");
static_assert(!std::is_move_assignable<Sass::Eval>::value, "Eval cannot rebind context");
static_assert(!std::is_copy_constructible<Sass::Emitter>::value, "Emitter owns its output");
static_assert(!std::is_copy_assignable<Sass::Emitter>::value, "Emitter owns its output");
static_assert(std::is_move_constructible<Sass::Emitter>::value, "Emitter can transfer its output");
static_assert(!std::is_move_assignable<Sass::Emitter>::value, "Emitter options cannot be rebound");
static_assert(!std::is_copy_constructible<Sass::Inspect>::value, "Inspect owns its output");
static_assert(!std::is_move_constructible<Sass::Inspect>::value, "Inspect remains immovable");
static_assert(!std::is_copy_constructible<Sass::Cssize>::value, "Cssize owns its output");
static_assert(!std::is_move_constructible<Sass::Cssize>::value, "Cssize remains immovable");
static_assert(!std::is_copy_constructible<Sass::Logger>::value, "Logger owns its stream");
static_assert(!std::is_copy_assignable<Sass::Logger>::value, "Logger owns its stream");
static_assert(std::is_move_constructible<Sass::Logger>::value == std::is_move_constructible<sass::ostream>::value,
  "Logger move construction follows stream support");
static_assert(std::is_move_assignable<Sass::Logger>::value == std::is_move_assignable<sass::ostream>::value,
  "Logger move assignment follows stream support");

namespace {

void require(bool condition, const char* message)
{
  TEST_REQUIRE(condition, message);
}

bool isFalse(const Sass::ValueObj& value)
{
  return value->isaBoolean() && !value->isaBoolean()->value();
}

}

int main()
{
  TEST_BEGIN();
  using namespace Sass;
  const SourceSpan span;
  ValueObj f(new Boolean(span, false)), t(new Boolean(span, true));

  TEST_CASE("hashed assignments invalidate exposed references", [&] {
    Hashed<ValueObj, ValueObj> source, destination, expected;
    source.insertOrSet(f, t);
    destination.insertOrSet(t, f);
    destination.hash();
    destination = source;
    require(destination.hash() == source.hash() && destination.at(f) == t, "hashed copy assignment");
    auto& retained = destination.elements();
    destination.hash();
    destination = source;
    retained[f] = f;
    expected.insertOrSet(f, f);
    require(destination.hash() == expected.hash(), "hashed assignment preserves exposed-reference invalidation");
    source.hash();
    destination = std::move(source);
    expected.insertOrSet(f, t);
    require(destination.hash() == expected.hash() && destination.at(f) == t, "hashed move assignment");
    retained[f] = f;
    expected.insertOrSet(f, f);
    require(destination.hash() == expected.hash(), "hashed move preserves exposed-reference invalidation");
    destination = destination;
    destination = std::move(destination);
    require(destination.hash() == expected.hash(), "hashed self assignment");
  });

  TEST_CASE("map insertion erasure and retained references update hashes", [&] {
  Map map(span), expectedMap(span);
  map.insertOrSet(f, f);
  map.hash();
  map.insertOrSet(t, t);
  expectedMap.insertOrSet(f, f);
  expectedMap.insertOrSet(t, t);
  require(map == expectedMap && map.hash() == expectedMap.hash(), "map insertion hash");
  map.erase(f);
  Map erasedMap(span);
  erasedMap.insertOrSet(t, t);
  require(map == erasedMap && map.hash() == erasedMap.hash(), "map erasure hash");

  auto& entries = map.elements();
  map.hash();
  entries[f] = t;
  Map exposedMap(span);
  exposedMap.insertOrSet(t, t);
  exposedMap.insertOrSet(f, t);
  require(map == exposedMap && map.hash() == exposedMap.hash(), "retained map reference hash");
  Map iteratorSource(span);
  iteratorSource.insertOrSet(f, t);
  iteratorSource.insertOrSet(t, t);
  auto it = iteratorSource.find(f);
  iteratorSource.hash();
  it.value() = f;
  Map iteratorMap(span);
  iteratorMap.insertOrSet(t, t);
  iteratorMap.insertOrSet(f, f);
  require(iteratorSource == iteratorMap && iteratorSource.hash() == iteratorMap.hash(), "retained map iterator hash");
  });

  TEST_CASE("list mutations metadata and vector ownership update hashes", [&] {
  List list(span), expectedList(span);
  list.append(f);
  list.append(t);
  Iterator first(&list, false), end(&list, true);
  end = first;
  require(end == first && *end == f.ptr(), "copy-assigned iterator position");
  ++first;
  end = std::move(first);
  require(*end == t.ptr(), "move-assigned iterator position");
  list.hash();
  list.eraseIf(isFalse);
  expectedList.append(t);
  require(list == expectedList && list.hash() == expectedList.hash(), "list eraseIf hash");
  auto position = list.end();
  list.hash();
  list.insert(position, f);
  expectedList.append(f);
  require(list == expectedList && list.hash() == expectedList.hash(), "list insert hash");
  auto& values = list.elements();
  list.hash();
  values[0] = f;
  List exposedList(span);
  exposedList.append(f);
  exposedList.append(f);
  require(list == exposedList && list.hash() == exposedList.hash(), "retained list reference hash");

  List metadata(span), expectedMetadata(span);
  metadata.append(f);
  metadata.hash();
  metadata.separator(SASS_COMMA);
  metadata.hash();
  metadata.hasBrackets(true);
  expectedMetadata.append(f);
  expectedMetadata.separator(SASS_COMMA);
  expectedMetadata.hasBrackets(true);
  require(metadata == expectedMetadata && metadata.hash() == expectedMetadata.hash(), "list metadata hash");

  List original(span);
  original.append(t);
  original.hash();
  List copied(&original);
  require(copied == original && copied.hash() == original.hash(), "copied list hash");
  static_cast<Vectorized<Value>&>(metadata) = static_cast<const Vectorized<Value>&>(original);
  List assigned(span, {t}, SASS_COMMA, true);
  require(metadata == assigned && metadata.hash() == assigned.hash(), "assigned list hash");

  Vectorized<Value> source;
  source.append(t);
  source.hash();
  Vectorized<Value> moved(std::move(source));
  const Vectorized<Value>& movedSource = source;
  Vectorized<Value> expectedSource(movedSource.elements());
  require(source.hash() == expectedSource.hash(), "moved-from vector hash");
  Vectorized<Value> expectedMoved;
  expectedMoved.append(t);
  require(moved.hash() == expectedMoved.hash(), "moved vector hash");
  });

  TEST_CASE("selector and map-key hashes remain stable after mutation", [&] {
  SimpleSelectorObj a(new ClassSelector(span, "a")), b(new ClassSelector(span, "b"));
  CompoundSelector compound(span), expectedCompound(span);
  compound.append(a);
  compound.hash();
  compound.append(b);
  expectedCompound.append(a);
  expectedCompound.append(b);
  require(compound.hash() == expectedCompound.hash() && compound == expectedCompound, "compound selector hash");

  CplxSelComponentObj component(new CplxSelComponent(span, {}, new CompoundSelector(span)));
  ComplexSelector complex(span), expectedComplex(span);
  complex.hash();
  complex.append(component);
  expectedComplex.append(component);
  require(complex.hash() == expectedComplex.hash() && complex == expectedComplex, "complex selector hash");

  ComplexSelectorObj child(new ComplexSelector(span));
  SelectorList selectors(span), expectedSelectors(span);
  selectors.hash();
  selectors.append(child);
  expectedSelectors.append(child);
  require(selectors.hash() == expectedSelectors.hash() && selectors == expectedSelectors, "selector list hash");

  Map expectedKeyMap(span);
  expectedKeyMap.insertOrSet(t, t);
  expectedKeyMap.insertOrSet(f, f);
  ValueObj mapKey(new Map(span)), expectedKey(new Map(&expectedKeyMap));
  Map* keyMap = mapKey->isaMap();
  keyMap->insertOrSet(f, f);
  keyMap->hash();
  keyMap->insertOrSet(t, t);
  std::unordered_set<ValueObj, ObjHash, ObjEquality> keys;
  keys.insert(mapKey);
  require(keys.count(expectedKey) == 1, "equal map key lookup");
  });
  return TEST_END();
}
