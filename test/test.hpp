/* SPDX-License-Identifier: MIT
 * Repository-authored native C++ test harness; see ../LICENSE.
 */
#ifndef LIBSASS_NATIVE_CPP_TEST_H
#define LIBSASS_NATIVE_CPP_TEST_H

#include "assertions/assert.h"

#include <cstdio>
#include <cstdlib>

namespace libsass_test {

template <typename Test>
void run_case(const char* name, Test test, bool allow_skip = false)
{
  test_case_begin(name);
  test();
  test_case_end(allow_skip);
}

inline int end()
{
  return test_end();
}

} // namespace libsass_test

#define TEST_BEGIN() ::libsass_test::test_begin(__FILE__)
#define TEST_CASE(name, ...) ::libsass_test::run_case(name, __VA_ARGS__)
#define TEST_CASE_SKIP(name, ...) ::libsass_test::run_case(name, __VA_ARGS__, true)
#define TEST_RUN(expression) TEST_CASE(#expression, [&] { expression; })
#define TEST_RUN_SKIP(expression) TEST_CASE_SKIP(#expression, [&] { expression; })
#define TEST_END() ::libsass_test::end()
#define TEST_CHECK(expression) assert(expression)
#define TEST_REQUIRE(expression, message) do { \
  ::libsass_test::test_assertion_record(); \
  if (!(expression)) ::libsass_test::test_assertion_failed( \
    #expression, message, __FILE__, __LINE__); \
} while (0)

#endif
