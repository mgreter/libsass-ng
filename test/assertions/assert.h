/* SPDX-License-Identifier: MIT
 * Repository-authored; see ../../LICENSE.
 * Intentionally no guard: the standard assert header may be included repeatedly.
 * Keep NDEBUG unchanged because it also affects internal container layouts.
 */
#include_next <assert.h>
#include <stdio.h>
#include <stdlib.h>

#undef assert
#define assert(expression) ((expression) ? (void)0 : \
  (fprintf(stderr, "[FAIL] %s:%d: assertion failed: %s\n", \
	__FILE__, __LINE__, #expression), abort()))
