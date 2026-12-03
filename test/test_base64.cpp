#include "../src/capi_sass.hpp"
#include "../src/base64vlq.hpp"
#include "../src/b64/cencode.hpp"
#include "../src/b64/encode.hpp"

#include <cassert>
#include <climits>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>

static_assert(std::is_copy_assignable<Sass::Base64VLQ>::value, "VLQ encoder should be copy assignable");
static_assert(std::is_move_assignable<Sass::Base64VLQ>::value, "VLQ encoder should be move assignable");

int main()
{
  TEST_BEGIN();
  TEST_CASE("VLQ signed integer encoding", [] {
    Sass::Base64VLQ vlq, other;
    vlq = other;
    vlq = std::move(other);
    sass::string mappings;
    vlq.encode(mappings, 0);
    vlq.encode(mappings, 1);
    vlq.encode(mappings, -1);
    vlq.encode(mappings, 16);
    assert(mappings == "ACDgB");
  });
  TEST_CASE("base64 block encoding and step-count overflow", [] {
    base64::base64_encodestate state;
    base64::base64_init_encodestate(&state);
    state.stepcount = INT_MAX;
    char result[8];
    int length = base64::base64_encode_block("abc", 3, result, &state);
    length += base64::base64_encode_blockend(result + length, &state);
    assert(std::string(result, length) == "YWJj");
    assert(state.stepcount == INT_MAX);
  });
  TEST_CASE("stream and small-buffer base64 encoding", [] {
    std::string input;
    std::string expected;
    for (int i = 0; i < 50; ++i) {
      input += "abc";
      expected += "YWJj";
    }
    input += "f";
    expected += "Zg==";
    std::istringstream source(input);
    std::ostringstream encoded;
    base64::encoder encoder(2);
    encoder.encode(source, encoded);
    assert(encoded.str() == expected);
    for (int bufferSize : {1, 2, 3, 4}) {
      for (const auto& pair : {std::make_pair("", ""), std::make_pair("f", "Zg=="),
        std::make_pair("fo", "Zm8="), std::make_pair("foo", "Zm9v"),
        std::make_pair("foobar", "Zm9vYmFy")}) {
        std::istringstream in(pair.first);
        std::ostringstream out;
        base64::encoder small(bufferSize);
        small.encode(in, out);
        assert(out.str() == pair.second);
      }
    }
  });
  TEST_CASE("invalid base64 encoder buffer sizes", [] {
    for (int bufferSize : {0, -1, INT_MAX}) {
      std::istringstream in("abc");
      std::ostringstream out;
      base64::encoder invalid(bufferSize);
      bool threw = false;
      try { invalid.encode(in, out); }
      catch (const std::invalid_argument&) { threw = true; }
      assert(threw && out.str().empty());
    }
  });
  return TEST_END();
}
