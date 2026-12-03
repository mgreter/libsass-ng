.RECIPEPREFIX := >
.DEFAULT_GOAL := test
CC ?= cc
CXX ?= c++
CFLAGS ?= -g -O1 -fno-omit-frame-pointer
CXXFLAGS ?= -g -O1 -fno-omit-frame-pointer
LIBSASS_CPPSTD ?= c++11
LIBSASS_TEST_LIB ?= ../lib/libsass.a
TEST_BUILD_DIR ?= build/native
TEST_WRAP ?= auto
TEST_LIBS ?= -pthread -lm

# Preserve NDEBUG: it affects internal container layouts as well as assertions.
TEST_ASSERT_FLAGS := -I$(abspath assertions)
override CPPFLAGS += -I$(abspath ../include) -I$(abspath ../src)
override CFLAGS += -std=c99 $(EXTRA_CFLAGS)
override CXXFLAGS += -std=$(LIBSASS_CPPSTD) $(EXTRA_CXXFLAGS)
override LDFLAGS += $(EXTRA_LDFLAGS)
ifeq ($(DEBUG),1)
override CPPFLAGS += -DDEBUG -DDEBUG_LVL=NONE
endif

# A make-built external archive normally has adjacent build metadata. Reject
# known mismatches rather than linking incompatible debug/release layouts.
LIBSASS_TEST_CONFIG ?= $(abspath $(dir $(LIBSASS_TEST_LIB))/../.build-config)
ifneq ($(abspath $(LIBSASS_TEST_LIB)),$(abspath ../lib/libsass.a))
ifneq (,$(wildcard $(LIBSASS_TEST_CONFIG)))
LIBRARY_CXXFLAGS := $(shell sed -n 's/^CXXFLAGS=//p' $(LIBSASS_TEST_CONFIG))
TEST_ABI_FLAGS := $(CPPFLAGS) $(CXXFLAGS)
ifneq ($(filter -DDEBUG -DDEBUG=%,$(LIBRARY_CXXFLAGS)),)
ifeq ($(filter -DDEBUG -DDEBUG=%,$(TEST_ABI_FLAGS)),)
$(error External library defines DEBUG; pass DEBUG=1 to match $(LIBSASS_TEST_CONFIG))
endif
else
ifneq ($(filter -DDEBUG -DDEBUG=%,$(TEST_ABI_FLAGS)),)
$(error External library does not define DEBUG; omit DEBUG=1 to match $(LIBSASS_TEST_CONFIG))
endif
endif
ifneq ($(if $(filter -DNDEBUG -DNDEBUG=%,$(LIBRARY_CXXFLAGS)),1,0),$(if $(filter -DNDEBUG -DNDEBUG=%,$(TEST_ABI_FLAGS)),1,0))
$(error External library NDEBUG mismatch; match CXXFLAGS to $(LIBSASS_TEST_CONFIG))
endif
endif
endif

EXEEXT :=
PLUGIN_EXT := so
PLUGIN_FLAGS := -shared -fPIC
PLUGIN_LIBS := -ldl
HOST_OS := $(shell uname -s)
TEST_TARGET := $(shell $(CXX) -dumpmachine)
ifneq (,$(findstring mingw,$(TEST_TARGET)))
EXEEXT := .exe
PLUGIN_EXT := dll
PLUGIN_FLAGS := -shared
PLUGIN_LIBS :=
# Git's shell prepends its own DLL directory. Restore the selected toolchain
# for test processes, without globally forcing a static C++ runtime.
TEST_RUNTIME_PATH ?= $(dir $(shell command -v $(firstword $(CXX))))
TEST_RUN_ENV = PATH="$$(cygpath -u '$(TEST_RUNTIME_PATH)'):$$PATH"
# Late-thread teardown deliberately exercises deep recursive destruction.
THREAD_STACK_FLAGS := -Wl,--stack,67108864
# Allocation sweeps need consistent new/delete interception across exceptions.
API_995_FLAGS := -static-libstdc++ -static-libgcc -DTEST_API_995_STATIC_RUNTIME
endif
ifeq ($(HOST_OS),Darwin)
PLUGIN_EXT := dylib
PLUGIN_FLAGS := -dynamiclib -fPIC
PLUGIN_LIBS :=
endif
ifneq (,$(filter FreeBSD OpenBSD,$(HOST_OS)))
PLUGIN_LIBS :=
endif

# Probe the actual linker, not the compiler's brand. Users may disable wrapping.
ifeq ($(TEST_WRAP),auto)
override TEST_WRAP := $(if $(findstring GNU,$(shell $(CXX) -Wl,--version 2>/dev/null)),yes,no)
endif
ifeq (,$(filter yes no,$(TEST_WRAP)))
$(error TEST_WRAP must be auto, yes, or no)
endif
ifeq ($(TEST_WRAP),yes)
JSON_WRAP_FLAGS := -DTEST_JSON_LIBRARY -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free
API_REALLOC_FLAGS := -DTEST_API_WRAP_REALLOC -Wl,--wrap=realloc
# The entropy symbol is specific to libstdc++, not merely to GNU ld.
ifneq (,$(wildcard $(shell $(CXX) -print-file-name=libstdc++.a)))
HASH_ENTROPY_FLAGS := -DTEST_HASH_ENTROPY_FAILURE -Wl,--wrap=_ZNSt13random_device9_M_getvalEv
endif
ifneq (,$(findstring mingw,$(TEST_TARGET)))
RUNTIME_WIN_FLAGS := -DTEST_RUNTIME_WIN_FAILURES -Wl,--wrap=__imp_ReadFile,--wrap=__imp__wgetcwd,--wrap=free
API_995_FLAGS += -DTEST_API_995_WRAP_WRITE -Wl,--wrap=write
API_FOLLOWUP_FLAGS := -static-libstdc++ -static-libgcc -DTEST_FOLLOWUP_GNU_WRAP -Wl,--wrap=sass_free_memory,--wrap=write
endif
endif

CPP_TESTS := $(basename $(notdir $(wildcard test_*.cpp)))
C_TESTS := $(basename $(notdir $(wildcard test_*.c)))
# C and C++ share this source basename, but not a binary/object.
C_TESTS := $(patsubst test_external_callable,test_external_callable_c,$(C_TESTS))
NATIVE_TESTS := $(sort $(CPP_TESTS) $(C_TESTS) test_json_library test_harness)
BINARIES := $(addprefix $(TEST_BUILD_DIR)/,$(addsuffix $(EXEEXT),$(NATIVE_TESTS) test_harness_cpp))
C_OBJECTS := $(addprefix $(TEST_BUILD_DIR)/,$(addsuffix .o,$(C_TESTS)))
PLUGIN_FIXTURES := $(TEST_BUILD_DIR)/plugin-fixtures/fixture.$(PLUGIN_EXT) $(TEST_BUILD_DIR)/plugin-fixtures/no-version.$(PLUGIN_EXT)

.PHONY: test list clean library FORCE $(NATIVE_TESTS) test_string_utils
.DELETE_ON_ERROR:
.SECONDARY: $(C_OBJECTS)
test: $(NATIVE_TESTS)
>@echo "Native test aggregate completed: $(words $(NATIVE_TESTS)) suites (see explicit SKIP diagnostics)."
list:
>@$(foreach suite,$(NATIVE_TESTS),echo $(suite);)

# One shared prerequisite means one library build, never one per test process.
# External archives are read-only inputs and are never rebuilt here.
ifeq ($(abspath $(LIBSASS_TEST_LIB)),$(abspath ../lib/libsass.a))
ifneq ($(LIBSASS_TEST_READY),1)
library:
>+$(MAKE) -C .. $(if $(filter 1,$(DEBUG)),debug-static,static)
$(LIBSASS_TEST_LIB): | library
endif
endif

$(TEST_BUILD_DIR):
>@mkdir -p $@

$(TEST_BUILD_DIR)/.config: FORCE | $(TEST_BUILD_DIR)
>@printf '%s\n' 'CC=$(CC)' 'CXX=$(CXX)' 'CPPFLAGS=$(CPPFLAGS)' \
>  'CFLAGS=$(CFLAGS)' 'CXXFLAGS=$(CXXFLAGS)' 'LDFLAGS=$(LDFLAGS)' \
>  'LDLIBS=$(LDLIBS)' 'TEST_LIBS=$(TEST_LIBS)' 'TEST_WRAP=$(TEST_WRAP)' \
>  'LIBSASS_TEST_LIB=$(abspath $(LIBSASS_TEST_LIB))' > $@.new
>@if test -r $@ && cmp -s $@.new $@; then rm -f $@.new; else mv $@.new $@; fi
FORCE:

$(BINARIES) $(C_OBJECTS) $(PLUGIN_FIXTURES): $(TEST_BUILD_DIR)/.config Makefile
# <cassert> can mark the shim as a system include, outside -MMD output.
CPP_ASSERT_TESTS := $(filter-out test_json_release,$(CPP_TESTS)) test_json_library test_harness_cpp
TEST_CPPFLAGS := -include $(abspath test.hpp)
$(addprefix $(TEST_BUILD_DIR)/,$(addsuffix $(EXEEXT),$(CPP_ASSERT_TESTS))): assertions/assert.h test.hpp
$(TEST_BUILD_DIR)/test_json_release$(EXEEXT): test.hpp

$(TEST_BUILD_DIR)/%.o: %.c test.h | $(TEST_BUILD_DIR)
>$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $(abspath $<)
$(TEST_BUILD_DIR)/test_external_callable_c.o: test_external_callable.c test.h | $(TEST_BUILD_DIR)
>$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $(abspath $<)

$(addprefix $(TEST_BUILD_DIR)/,$(addsuffix $(EXEEXT),$(C_TESTS))): %$(EXEEXT): %.o $(LIBSASS_TEST_LIB)
>$(CXX) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) $(TEST_LIBS) $(LDLIBS)

$(TEST_BUILD_DIR)/%$(EXEEXT): %.cpp $(LIBSASS_TEST_LIB) | $(TEST_BUILD_DIR)
>$(CXX) $(TEST_CPPFLAGS) $(TEST_ASSERT_FLAGS) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP $(LDFLAGS) -o $@ $(abspath $<) $(LIBSASS_TEST_LIB) $(TEST_LIBS) $(LDLIBS)

$(TEST_BUILD_DIR)/test_release_queue$(EXEEXT): private override LDFLAGS += $(THREAD_STACK_FLAGS)
$(TEST_BUILD_DIR)/test_runtime_995$(EXEEXT): private override LDFLAGS += $(RUNTIME_WIN_FLAGS)
$(TEST_BUILD_DIR)/test_api_995$(EXEEXT): private override LDFLAGS += $(API_995_FLAGS)
$(TEST_BUILD_DIR)/test_api_followups_faults$(EXEEXT): private override LDFLAGS += $(API_FOLLOWUP_FLAGS)
$(TEST_BUILD_DIR)/test_api_public_reachability$(EXEEXT): private override LDFLAGS += $(API_REALLOC_FLAGS)
$(TEST_BUILD_DIR)/test_hash_entropy_failure$(EXEEXT): private override LDFLAGS += $(HASH_ENTROPY_FLAGS)

# The release-only JSON implementation must retain its disabled assertions.
$(TEST_BUILD_DIR)/test_json$(EXEEXT) $(TEST_BUILD_DIR)/test_json_release$(EXEEXT): $(TEST_BUILD_DIR)/%$(EXEEXT): %.cpp | $(TEST_BUILD_DIR)
>$(CXX) $(if $(filter %/test_json$(EXEEXT),$@),$(TEST_CPPFLAGS) $(TEST_ASSERT_FLAGS)) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP $(LDFLAGS) -o $@ $(abspath $<) $(TEST_LIBS) $(LDLIBS)
ifeq ($(TEST_WRAP),yes)
$(TEST_BUILD_DIR)/test_json_library$(EXEEXT): test_json.cpp $(LIBSASS_TEST_LIB) test.hpp | $(TEST_BUILD_DIR)
>$(CXX) $(TEST_CPPFLAGS) $(TEST_ASSERT_FLAGS) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP $(LDFLAGS) $(JSON_WRAP_FLAGS) -o $@ $(abspath $<) $(LIBSASS_TEST_LIB) $(TEST_LIBS) $(LDLIBS)
else
test_json_library:
>@echo "[SUITE SKIP] test_json_library: GNU linker allocation wrapping unavailable (TEST_WRAP=$(TEST_WRAP))"
endif

$(TEST_BUILD_DIR)/plugin-fixtures:
>@mkdir -p $@
$(TEST_BUILD_DIR)/plugin-fixtures/fixture.$(PLUGIN_EXT): plugin_fixture.c | $(TEST_BUILD_DIR)/plugin-fixtures
>$(CC) $(CPPFLAGS) $(CFLAGS) $(PLUGIN_FLAGS) $(LDFLAGS) -o $@ $< $(LDLIBS)
$(TEST_BUILD_DIR)/plugin-fixtures/no-version.$(PLUGIN_EXT): plugin_fixture.c | $(TEST_BUILD_DIR)/plugin-fixtures
>$(CC) $(CPPFLAGS) $(CFLAGS) $(PLUGIN_FLAGS) $(LDFLAGS) -DTEST_PLUGIN_NO_VERSION -o $@ $< $(LDLIBS)
$(TEST_BUILD_DIR)/test_plugin_loading$(EXEEXT): private override LDLIBS += $(PLUGIN_LIBS)
test_plugin_loading: $(PLUGIN_FIXTURES)

# Each suite is a make job with private files, not a nested worker pool.
RUN_TESTS := $(filter-out test_harness,$(NATIVE_TESTS))
ifneq ($(TEST_WRAP),yes)
RUN_TESTS := $(filter-out test_json_library,$(RUN_TESTS))
endif
$(RUN_TESTS): %: $(TEST_BUILD_DIR)/%$(EXEEXT)
>@mkdir -p $(TEST_BUILD_DIR)/run/$@
>@cp -R module-comment-fixtures $(TEST_BUILD_DIR)/run/$@/
>@echo "[SUITE RUN] $@"
>@cd $(TEST_BUILD_DIR)/run/$@ && { $(TEST_RUN_ENV) "$(abspath $<)" $(if $(filter test_plugin_loading,$@),$(abspath $(PLUGIN_FIXTURES))) \
>  $(if $(filter test_api_995,$@),&& $(TEST_RUN_ENV) "$(abspath $<)" --pwd-only); } > output.log 2>&1; \
>  status=$$?; cat output.log; \
>  if test $$status -eq 77; then echo "[SUITE SKIP] $@"; \
>  elif test $$status -ne 0; then echo "[SUITE FAIL] $@ ($$status)"; exit $$status; \
>  else echo "[SUITE PASS] $@"; fi

# Preserve the old spelling without executing the same program twice.
test_string_utils: test_util_string

$(TEST_BUILD_DIR)/test_harness$(EXEEXT): harness_selftest.c test.h | $(TEST_BUILD_DIR)
>$(CC) $(CPPFLAGS) $(CFLAGS) -DNDEBUG $(LDFLAGS) -o $@ $< $(LDLIBS)
$(TEST_BUILD_DIR)/test_harness_cpp$(EXEEXT): harness_selftest.cpp assertions/assert.h test.hpp | $(TEST_BUILD_DIR)
>$(CXX) $(TEST_CPPFLAGS) $(TEST_ASSERT_FLAGS) $(CPPFLAGS) $(CXXFLAGS) -DNDEBUG $(LDFLAGS) -o $@ $< $(TEST_LIBS) $(LDLIBS)
test_harness: $(TEST_BUILD_DIR)/test_harness$(EXEEXT) $(TEST_BUILD_DIR)/test_harness_cpp$(EXEEXT)
>@echo "[SUITE RUN] test_harness"
>@$(TEST_RUN_ENV) "$(abspath $<)" > $(TEST_BUILD_DIR)/harness-pass.log 2>&1; status=$$?; cat $(TEST_BUILD_DIR)/harness-pass.log; exit $$status
>@$(TEST_RUN_ENV) "$(abspath $(TEST_BUILD_DIR)/test_harness_cpp$(EXEEXT))" > $(TEST_BUILD_DIR)/harness-cpp-pass.log 2>&1; status=$$?; cat $(TEST_BUILD_DIR)/harness-cpp-pass.log; exit $$status
>@ulimit -c 0; if $(TEST_RUN_ENV) "$(abspath $(TEST_BUILD_DIR)/test_harness_cpp$(EXEEXT))" fail > $(TEST_BUILD_DIR)/harness-cpp-fail.log 2>&1; then exit 1; fi
>@grep -q 'assertion failed:' $(TEST_BUILD_DIR)/harness-cpp-fail.log
>@grep -q ':: failure diagnostics name their case' $(TEST_BUILD_DIR)/harness-cpp-fail.log
>@grep -q '3 cases, 5 assertions' $(TEST_BUILD_DIR)/harness-cpp-pass.log
>@for mode in fail empty no-assertions; do \
>  if $(TEST_RUN_ENV) "$(abspath $<)" $$mode > $(TEST_BUILD_DIR)/harness-$$mode.log 2>&1; then \
>    echo "Harness incorrectly accepted $$mode"; exit 1; fi; \
>  grep -q 'assertion failed:' $(TEST_BUILD_DIR)/harness-$$mode.log || exit 1; \
>  grep -q '\[FAIL\]' $(TEST_BUILD_DIR)/harness-$$mode.log || exit 1; \
>done
>@grep -q 'intentional failure' $(TEST_BUILD_DIR)/harness-fail.log
>@grep -q 'harness failure control' $(TEST_BUILD_DIR)/harness-fail.log
>@grep -q 'harness_selftest.c:' $(TEST_BUILD_DIR)/harness-fail.log
>@echo "[PASS] harness rejects failing named cases and empty execution under NDEBUG"
>@echo "[SUITE PASS] test_harness"

clean:
>rm -rf $(TEST_BUILD_DIR)

-include $(wildcard $(TEST_BUILD_DIR)/*.d)
