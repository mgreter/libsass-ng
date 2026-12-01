#include "../src/comparators.hpp"
#include "../src/visitor_css.hpp"
#include "../src/visitor_expression.hpp"
#include "../src/visitor_selector.hpp"
#include "../src/visitor_statement.hpp"
#include "../src/visitor_value.hpp"

#include <type_traits>
#include <utility>

template <class T>
class public_deletion {
  template <class U>
  static auto check(int) -> decltype(delete std::declval<U*>(), std::true_type{});
  template <class>
  static std::false_type check(...);
public:
  static const bool value = decltype(check<T>(0))::value;
};

template <class T>
void check_interface()
{
  static_assert(!public_deletion<T>::value, "interface must not allow deletion through base");
  static_assert(!std::has_virtual_destructor<T>::value, "interface destructor must remain nonvirtual");
}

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
  check_interface<Sass::Equatable<int>>();
  check_interface<Sass::Comparable<int>>();
  check_interface<Sass::HashCodeProvider>();
  check_interface<Sass::Hashable>();
  check_interface<Sass::CssVisitor<int>>();
  check_interface<Sass::CssVisitable<int>>();
  check_interface<Sass::ExpressionVisitor<int>>();
  check_interface<Sass::ExpressionVisitable<int>>();
  check_interface<Sass::SelectorVisitor<int>>();
  check_interface<Sass::SelectorVisitable<int>>();
  check_interface<Sass::StatementVisitor<int>>();
  check_interface<Sass::StatementVisitable<int>>();
  check_interface<Sass::ValueVisitor<int>>();
  check_interface<Sass::ValueVisitable<int>>();
  static_assert(std::is_copy_constructible<Cached>::value, "cached value must remain copyable");
  static_assert(std::is_move_constructible<Cached>::value, "cached value must remain movable");
  static_assert(std::is_copy_assignable<Cached>::value, "cached value must remain copy assignable");
  static_assert(std::is_move_assignable<Cached>::value, "cached value must remain move assignable");
  static_assert(std::is_destructible<TestVisitable>::value, "concrete objects must remain destructible");
  Cached original;
  original.hash_ = 42;
  Cached copy(original), moved(std::move(copy));
  Cached assigned;
  assigned = moved;
  Cached move_assigned;
  move_assigned = std::move(assigned);
  if (move_assigned.hashed() != 42) return 1;
  bool destroyed = false;
  {
    TestVisitable object(7, destroyed);
    Sass::CssVisitable<int>* view = &object;
    if (view->accept(nullptr) != 7) return 1;
  }
  if (!destroyed) return 1;
  destroyed = false;
  TestVisitable* heap = new TestVisitable(9, destroyed);
  delete heap;
  if (!destroyed) return 1;
}
