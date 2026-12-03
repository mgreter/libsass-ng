/* SPDX-License-Identifier: MIT
 * Repository-authored native C test harness; see ../LICENSE.
 */
#ifndef LIBSASS_NATIVE_TEST_H
#define LIBSASS_NATIVE_TEST_H

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char* test_suite_name;
static const char* test_case_name;
static unsigned long test_case_count;
static unsigned long test_assertion_count;
static unsigned long test_case_assertions;

static void test_fail(const char* expression, const char* file, int line)
{
  fprintf(stderr, "[FAIL] %s :: %s\n%s:%d: assertion failed: %s\n",
    test_suite_name ? test_suite_name : "uninitialized suite",
    test_case_name ? test_case_name : "unregistered case", file, line, expression);
  fprintf(stderr, "%lu completed cases, %lu assertions; suite FAILED\n",
    test_case_count, test_assertion_count);
  /* Do not longjmp through a C++ library frame when a C callback fails. */
  exit(EXIT_FAILURE);
}

static void test_begin(const char* suite)
{
  test_suite_name = suite;
  test_case_name = NULL;
  test_case_count = test_assertion_count = 0;
  printf("[SUITE] %s\n", suite);
}

static void test_case_begin(const char* name)
{
  test_case_name = name;
  test_case_assertions = test_assertion_count;
  printf("[RUN] ");
  for (; *name; ++name) {
    if (*name == '\n') fputs("\\n", stdout);
    else if (*name == '\r') fputs("\\r", stdout);
    else if (*name == '\t') fputs("\\t", stdout);
    else putchar((unsigned char)*name);
  }
  putchar('\n');
  fflush(stdout);
}

static void test_case_end(void)
{
  if (test_assertion_count == test_case_assertions)
    test_fail("case executed at least one assertion", __FILE__, __LINE__);
  ++test_case_count;
  test_case_name = NULL;
}

static int test_end(void)
{
  if (!test_case_count || test_case_name)
    test_fail("suite completed at least one registered case", __FILE__, __LINE__);
  printf("[PASS] %s: %lu cases, %lu assertions\n",
    test_suite_name, test_case_count, test_assertion_count);
  return EXIT_SUCCESS;
}

/* Retain legacy assertion expressions, but never compile them out with NDEBUG. */
#undef assert
#define assert(expression) do { \
  ++test_assertion_count; \
  if (!(expression)) test_fail(#expression, __FILE__, __LINE__); \
} while (0)

#define TEST_BEGIN() test_begin(__FILE__)
#define TEST_CASE(name, expression) do { \
  test_case_begin(name); \
  expression; \
  test_case_end(); \
} while (0)
#define TEST_RUN(expression) TEST_CASE(#expression, expression)
#define TEST_END() test_end()

#endif
