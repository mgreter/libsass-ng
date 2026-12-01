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
  Sass::Base64VLQ vlq, other;
  vlq = other;
  vlq = std::move(other);
  sass::string mappings;
  vlq.encode(mappings, 0);
  vlq.encode(mappings, 1);
  vlq.encode(mappings, -1);
  vlq.encode(mappings, 16);
  assert(mappings == "ACDgB");

  base64::base64_encodestate state;
  base64::base64_init_encodestate(&state);
  state.stepcount = INT_MAX;
  char result[8];
  int length = base64::base64_encode_block("abc", 3, result, &state);
  length += base64::base64_encode_blockend(result + length, &state);
  assert(std::string(result, length) == "YWJj");
  assert(state.stepcount == INT_MAX);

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
}
