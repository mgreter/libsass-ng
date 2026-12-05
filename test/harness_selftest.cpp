/* SPDX-License-Identifier: MIT
 * Repository-authored; see ../LICENSE.
 */
#include <cassert>
#include <thread>
#include "test.hpp"
#include <cassert>

#ifndef NDEBUG
#error This control must preserve NDEBUG while keeping test assertions active.
#endif

int main(int argc, char**)
{
  int evaluations = 0;
  TEST_BEGIN();
  TEST_CASE("assertions evaluate once under NDEBUG", [&] {
    assert(++evaluations == 1);
  });
  TEST_CASE("assertion counters include worker threads", [&] {
    std::thread first([&] { assert(evaluations == 1); });
    std::thread second([&] { assert(evaluations == 1); });
    first.join();
    second.join();
    assert(evaluations == 1);
  });
  TEST_CASE("failure diagnostics name their case", [&] {
    if (argc > 1) assert(false && "C++ harness failure control");
    assert(evaluations == 1);
  });
  return TEST_END();
}
