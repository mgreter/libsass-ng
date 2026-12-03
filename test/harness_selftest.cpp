/* SPDX-License-Identifier: MIT
 * Repository-authored; see ../LICENSE.
 */
#include <cassert>
#include <cstdio>

#ifndef NDEBUG
#error This control must preserve NDEBUG while keeping test assertions active.
#endif

int main(int argc, char**)
{
  int evaluations = 0;
  assert(++evaluations == 1);
  if (argc > 1) assert(false && "C++ harness failure control");
  if (evaluations != 1) return 2;
  std::puts("C++ test assertions remain active without changing NDEBUG");
  return 0;
}
