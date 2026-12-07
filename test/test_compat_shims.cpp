#include "../src/shim/optional.hpp"
#include "../src/nonstd/string_view.hpp"
#include "../src/sfl/detail/type_traits/has_is_transparent.hpp"

#include <cassert>
#include <string>
#include <utility>

struct TransparentComparator { typedef void is_transparent; };
struct OpaqueComparator {};
static_assert(sfl::dtl::has_is_transparent<TransparentComparator, int>::value,
  "transparent comparator must be detected");
static_assert(!sfl::dtl::has_is_transparent<OpaqueComparator, int>::value,
  "opaque comparator must not be detected");

int main()
{
  TEST_BEGIN();
  TEST_CASE("optional copy and move transitions", [] {
    tl::optional<int> empty;
    tl::optional<int> value(42);
    tl::optional<int> copy(value);
    assert(copy.has_value() && *copy == 42);
    copy = empty;
    assert(!copy.has_value());
    copy = value;
    assert(copy.has_value() && *copy == 42);
    tl::optional<int> moved(std::move(copy));
    assert(moved.has_value() && *moved == 42);
    empty = std::move(moved);
    assert(empty.has_value() && *empty == 42);

    tl::optional<std::string> text(std::string("hello"));
    tl::optional<std::string> copied(text);
    assert(copied.has_value() && *copied == "hello");
    tl::optional<std::string> destination;
    destination = std::move(copied);
    assert(destination.has_value() && *destination == "hello");
    destination = tl::nullopt;
    assert(!destination.has_value());
    destination = text;
    assert(destination.has_value() && *destination == "hello");
  });
  TEST_CASE("string view literal lengths", [] {
    using namespace nonstd::literals::string_view_literals;
    const auto narrow = "a\0b"_sv;
    const auto wide = L"a\0b"_sv;
    const auto utf16 = u"a\0b"_sv;
    const auto utf32 = U"a\0b"_sv;
    assert(narrow.size() == 3 && narrow[1] == '\0' && narrow[2] == 'b');
    assert(wide.size() == 3 && wide[1] == L'\0' && wide[2] == L'b');
    assert(utf16.size() == 3 && utf16[1] == u'\0' && utf16[2] == u'b');
    assert(utf32.size() == 3 && utf32[1] == U'\0' && utf32[2] == U'b');
  });
  return TEST_END();
}
