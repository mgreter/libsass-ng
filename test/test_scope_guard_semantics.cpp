#include "../src/compiler.hpp"
#include "../src/environment.hpp"
#include "../src/callstack.hpp"

#include <type_traits>

template <typename T>
void check_guard()
{
  static_assert(!std::is_copy_constructible<T>::value, "scope guards must not be copied");
  static_assert(!std::is_copy_assignable<T>::value, "scope guards must not be copy assigned");
  static_assert(!std::is_move_constructible<T>::value, "scope guards must not be moved");
  static_assert(!std::is_move_assignable<T>::value, "scope guards must not be move assigned");
}

int main()
{
  TEST_BEGIN();
  TEST_CASE("scope guards are immovable and restore nested values", [] {
    check_guard<LocalOption<int>>();
    check_guard<LocalStack<int>>();
    check_guard<Sass::CallStackFrame>();
    check_guard<Sass::FnStackFrame>();
    check_guard<Sass::EnvFrame>();
    check_guard<Sass::EnvScope>();
    check_guard<Sass::ImportStackFrame>();

    int value = 1;
    {
      LocalOption<int> outer(value, 2);
      {
        LocalOption<int> inner(value, 3);
        assert(value == 3);
      }
      assert(value == 2);
    }
    assert(value == 1);
  });
  return TEST_END();
}
