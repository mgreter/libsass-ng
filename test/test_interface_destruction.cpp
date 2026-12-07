#include "../src/comparators.hpp"
#include "../src/visitor_css.hpp"
#include "../src/visitor_expression.hpp"
#include "../src/visitor_selector.hpp"
#include "../src/visitor_statement.hpp"
#include "../src/visitor_value.hpp"

#include <type_traits>
#include <utility>

#if defined(__GNUC__) && __GNUC__ == 4 && __GNUC_MINOR__ <= 8 && !defined(__clang__)
// GCC 4.8 does not check destructor access in a delete-expression SFINAE probe.
template <class T>
struct public_deletion : std::is_destructible<T> {};
#else
template <class T>
class public_deletion {
  template <class U>
  static auto check(int) -> decltype(delete std::declval<U*>(), std::true_type());
  template <class>
  static std::false_type check(...);
public:
  static const bool value = decltype(check<T>(0))::value;
};
#endif

struct PublicAbstract {
  virtual void run() = 0;
  ~PublicAbstract() = default;
};
struct ProtectedAbstract {
  virtual void run() = 0;
protected:
  ~ProtectedAbstract() = default;
};
static_assert(public_deletion<PublicAbstract>::value, "public destructor must be detected");
static_assert(!public_deletion<ProtectedAbstract>::value, "protected destructor must be detected");

template <class T>
void check_interface()
{
  static_assert(!public_deletion<T>::value, "interface must not allow deletion through base");
  static_assert(!std::has_virtual_destructor<T>::value, "interface destructor must remain nonvirtual");
}

template void check_interface<Sass::Equatable<int>>();
template void check_interface<Sass::Comparable<int>>();
template void check_interface<Sass::HashCodeProvider>();
template void check_interface<Sass::Hashable>();
template void check_interface<Sass::CssVisitor<int>>();
template void check_interface<Sass::CssVisitable<int>>();
template void check_interface<Sass::ExpressionVisitor<int>>();
template void check_interface<Sass::ExpressionVisitable<int>>();
template void check_interface<Sass::SelectorVisitor<int>>();
template void check_interface<Sass::SelectorVisitable<int>>();
template void check_interface<Sass::StatementVisitor<int>>();
template void check_interface<Sass::StatementVisitable<int>>();
template void check_interface<Sass::ValueVisitor<int>>();
template void check_interface<Sass::ValueVisitable<int>>();

struct Cached : Sass::Hashable {
  size_t hash() const override { return hash_; }
};

struct TestVisitable : Sass::CssVisitable<int> {
  TestVisitable(int value, bool& destroyed) : value(value), destroyed(destroyed) {}
  ~TestVisitable() { destroyed = true; }
  int accept(Sass::CssVisitor<int>*) override { return value; }
  int value;
  bool& destroyed;
};

int main()
{
  TEST_BEGIN();
  static_assert(std::is_copy_constructible<Cached>::value, "cached value must remain copyable");
  static_assert(std::is_move_constructible<Cached>::value, "cached value must remain movable");
  static_assert(std::is_copy_assignable<Cached>::value, "cached value must remain copy assignable");
  static_assert(std::is_move_assignable<Cached>::value, "cached value must remain move assignable");
  static_assert(std::is_destructible<TestVisitable>::value, "concrete objects must remain destructible");
  TEST_CASE("hashable values remain copyable and movable", [] {
    Cached original;
    original.hash_ = 42;
    Cached copy(original), moved(std::move(copy));
    Cached assigned;
    assigned = moved;
    Cached move_assigned;
    move_assigned = std::move(assigned);
    assert(move_assigned.hashed() == 42);
  });
  TEST_CASE("visitable interface dispatch and stack destruction", [] {
    bool destroyed = false;
    {
      TestVisitable object(7, destroyed);
      Sass::CssVisitable<int>* view = &object;
      assert(view->accept(nullptr) == 7);
    }
    assert(destroyed);
  });
  TEST_CASE("concrete visitable deletion", [] {
    bool destroyed = false;
    TestVisitable* heap = new TestVisitable(9, destroyed);
    delete heap;
    assert(destroyed);
  });
  return TEST_END();
}
