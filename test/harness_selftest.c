/* SPDX-License-Identifier: MIT
 * Repository-authored; see ../LICENSE.
 */
#include "test.h"

int main(int argc, char** argv)
{
  int evaluations = 0;
  TEST_BEGIN();
  if (argc == 2 && strcmp(argv[1], "fail") == 0) {
    TEST_CASE("intentional failure", assert(0 && "harness failure control"));
  } else if (argc == 2 && strcmp(argv[1], "empty") == 0) {
    return TEST_END();
  } else if (argc == 2 && strcmp(argv[1], "no-assertions") == 0) {
    TEST_CASE("assertion-free case", (void)0);
  } else {
    TEST_CASE("expressions evaluate once", assert(++evaluations == 1));
    TEST_CASE("assertions remain active under NDEBUG", assert(evaluations == 1));
  }
  return TEST_END();
}
