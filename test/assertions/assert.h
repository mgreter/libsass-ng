/* SPDX-License-Identifier: MIT
 * Repository-authored; see ../../LICENSE.
 * Intentionally no guard: the standard assert header may be included repeatedly.
 * Keep NDEBUG unchanged because it also affects internal container layouts.
 */
#ifndef _MSC_VER
#include_next <assert.h>
#endif
#include <atomic>
#include <cstdio>
#include <cstdlib>

#ifndef LIBSASS_CPP_TEST_ASSERTIONS
#define LIBSASS_CPP_TEST_ASSERTIONS
namespace libsass_test {
static const char* suite_name = nullptr;
static std::atomic<const char*> case_name(nullptr);
static std::atomic<unsigned long> case_count(0);
static std::atomic<unsigned long> assertion_count(0);
static unsigned long case_assertions = 0;

inline void test_begin(const char* suite)
{
	suite_name = suite;
	case_name.store(nullptr, std::memory_order_relaxed);
	case_count.store(0, std::memory_order_relaxed);
	assertion_count.store(0, std::memory_order_relaxed);
	std::printf("[SUITE] %s\n", suite);
}

inline void test_case_begin(const char* name)
{
	case_name.store(name, std::memory_order_release);
	case_assertions = assertion_count.load(std::memory_order_relaxed);
	std::printf("[RUN] %s\n", name);
	std::fflush(stdout);
}

inline void test_assertion_record()
{
	assertion_count.fetch_add(1, std::memory_order_relaxed);
}

inline void test_assertion_failed(const char* expression, const char* message,
	const char* file, int line)
{
	const char* active_case = case_name.load(std::memory_order_acquire);
	std::fprintf(stderr, "[FAIL] %s :: %s\n%s:%d: assertion failed: %s%s%s\n",
		suite_name ? suite_name : "uninitialized suite",
		active_case ? active_case : "unregistered case",
		file, line, expression, message ? ": " : "", message ? message : "");
	std::fprintf(stderr, "%lu completed cases, %lu assertions; suite FAILED\n",
		case_count.load(std::memory_order_relaxed),
		assertion_count.load(std::memory_order_relaxed));
	std::exit(EXIT_FAILURE);
}

inline void test_case_end(bool allow_skip = false)
{
	const char* active_case = case_name.load(std::memory_order_acquire);
	if (assertion_count.load(std::memory_order_relaxed) == case_assertions) {
		if (!allow_skip)
			test_assertion_failed("case executed at least one assertion", nullptr, __FILE__, __LINE__);
		std::printf("[SKIP] %s: no supported checks on this platform\n", active_case);
	}
	case_count.fetch_add(1, std::memory_order_relaxed);
	case_name.store(nullptr, std::memory_order_release);
}

inline int test_end()
{
	if (!case_count.load(std::memory_order_relaxed) ||
			case_name.load(std::memory_order_acquire))
		test_assertion_failed("suite completed at least one registered case", nullptr,
			__FILE__, __LINE__);
	std::printf("[PASS] %s: %lu cases, %lu assertions\n", suite_name,
		case_count.load(std::memory_order_relaxed),
		assertion_count.load(std::memory_order_relaxed));
	return EXIT_SUCCESS;
}
}
#endif

#undef assert
#define assert(expression) ((void)( \
	::libsass_test::test_assertion_record(), \
	(expression) ? 0 : (::libsass_test::test_assertion_failed( \
		#expression, nullptr, __FILE__, __LINE__), 0)))
