#define CRCPP_INCLUDE_ESOTERIC_CRC_DEFINITIONS
#include "../src/md5.hpp"

#include <cassert>

int main()
{
  const char data[] = "123456789";
  TEST_BEGIN();
  TEST_CASE("CRC reference vectors", [&] {
    const CRC::Parameters<crcpp_uint16, 16> riello = {0x1021, 0xB2AA, 0, true, true};
    const auto rielloTable = riello.MakeTable();
    assert(CRC::Calculate(data, 9, riello) == 0x63D0);
    assert(CRC::Calculate(data, 9, rielloTable) == 0x63D0);
    assert(CRC::Calculate(data, 9, CRC::CRC_8_NRSC5()) == 0xF7);
    assert(CRC::Calculate(data, 9, CRC::CRC_8_HDLC()) == 0x2F);
  });
  TEST_CASE("CRC bitwise continuation", [&] {
    const auto& params = CRC::CRC_32();
    const auto table = params.MakeTable();
    const auto expected = CRC::Calculate(data, 9, params);
    const auto first = CRC::CalculateBits(data, 32, params);
    const auto firstTable = CRC::CalculateBits(data, 32, table);
    assert(CRC::CalculateBits(data + 4, 40, params, first) == expected);
    assert(CRC::CalculateBits(data + 4, 40, table, firstTable) == expected);
  });
  return TEST_END();
}
