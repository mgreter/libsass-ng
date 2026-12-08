ifneq ($(filter 0.% 1.% 2.% 3.%,$(MAKE_VERSION)),)
$(error GNU make 4.0 or newer required)
endif
ifeq ($(OS),Windows_NT)
ifeq ($(origin SHELL),default)
SHELL := cmd.exe
endif
ifeq ($(origin CC),default)
CC := gcc
endif
ifeq ($(origin CXX),default)
CXX := g++
endif
endif
CMD_SHELL := $(filter cmd cmd.exe CMD.EXE,$(notdir $(subst \,/,$(SHELL))))
ifneq ($(CMD_SHELL),)
ifeq ($(origin .SHELLFLAGS),default)
.SHELLFLAGS := /c
endif
endif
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
TEST_COMPILE_LIB_FLAGS = $(filter -pthread -pthreads -fopenmp,$(TEST_LIBS) $(LDLIBS))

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
LIBRARY_CXXFLAGS := $(shell sed -n "s/^CXXFLAGS=//p" "$(LIBSASS_TEST_CONFIG)" || echo __CONFIG_READ_FAILED__)
ifneq ($(findstring __CONFIG_READ_FAILED__,$(LIBRARY_CXXFLAGS)),)
$(error Cannot read external library configuration $(LIBSASS_TEST_CONFIG); sed is required)
endif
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
ifeq ($(OS),Windows_NT)
HOST_OS := Windows
else
HOST_OS := $(shell uname -s)
endif
TEST_TARGET := $(shell $(CXX) -dumpmachine || echo __CXX_PROBE_FAILED__)
ifneq ($(findstring __CXX_PROBE_FAILED__,$(TEST_TARGET)),)
$(error Cannot run C++ compiler $(CXX) -dumpmachine)
endif
ifneq (,$(findstring linux,$(TEST_TARGET)))
override TEST_LIBS += -ldl
endif
ifneq (,$(findstring mingw,$(TEST_TARGET)))
EXEEXT := .exe
PLUGIN_EXT := dll
PLUGIN_FLAGS := -shared
PLUGIN_LIBS :=
# Git's shell prepends its own DLL directory. Restore the selected toolchain
# for test processes, without globally forcing a static C++ runtime.
ifeq ($(CMD_SHELL),)
TEST_RUNTIME_PATH ?= $(dir $(shell command -v $(firstword $(CXX))))
TEST_RUN_ENV = PATH="$$(cygpath -u '$(TEST_RUNTIME_PATH)'):$$PATH"
NATIVE_RUNTIME_DIR := $(shell cygpath -m '$(TEST_RUNTIME_PATH)')
endif
ifneq ($(CMD_SHELL),)
NATIVE_RUNTIME_DIR := $(if $(TEST_RUNTIME_PATH),$(TEST_RUNTIME_PATH),$(dir $(subst \,/,$(firstword $(shell where $(firstword $(CXX)))))))
endif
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
TEST_LINKER_VERSION := $(shell $(CXX) -Wl,--version 2>&1 || echo __LINKER_PROBE_FAILED__)
ifneq ($(findstring __LINKER_PROBE_FAILED__,$(TEST_LINKER_VERSION)),)
$(error Linker version probe failed; check the toolchain or set TEST_WRAP=no)
endif
override TEST_WRAP := $(if $(findstring GNU,$(TEST_LINKER_VERSION)),yes,no)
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
C_OBJECTS := $(addprefix $(TEST_BUILD_DIR)/,$(addsuffix .o,$(C_TESTS))) $(TEST_BUILD_DIR)/test_harness.c.o
CPP_OBJECTS := $(addprefix $(TEST_BUILD_DIR)/,$(addsuffix .cpp.o,$(CPP_TESTS) test_json_library test_harness_cpp test-native))
PLUGIN_FIXTURES := $(TEST_BUILD_DIR)/plugin-fixtures/fixture.$(PLUGIN_EXT) $(TEST_BUILD_DIR)/plugin-fixtures/no-version.$(PLUGIN_EXT)

.PHONY: test build-suites list clean library FORCE $(NATIVE_TESTS) test_string_utils
.DELETE_ON_ERROR:
.SECONDARY: $(C_OBJECTS) $(CPP_OBJECTS)
NATIVE_TEST_JOBS ?= $(or $(patsubst -j%,%,$(filter -j%,$(MAKEFLAGS))),1)
NATIVE_TEST_ARGS ?=
SASS_TEST_TIMEOUT ?=
NATIVE_RUNNER := $(TEST_BUILD_DIR)/test-native$(EXEEXT)
NATIVE_BUILD_BINARIES := $(if $(filter yes,$(TEST_WRAP)),$(BINARIES),$(filter-out $(TEST_BUILD_DIR)/test_json_library$(EXEEXT),$(BINARIES)))

NATIVE_BUILD_PATH := $(abspath $(TEST_BUILD_DIR))
NATIVE_FIXTURES_PATH := $(abspath module-comment-fixtures)
ifeq ($(HOST_OS),Windows)
ifeq ($(EXEEXT),.exe)
ifeq ($(CMD_SHELL),)
NATIVE_BUILD_PATH := $(shell cygpath -m '$(NATIVE_BUILD_PATH)' || echo __PATH_CONVERSION_FAILED__)
NATIVE_FIXTURES_PATH := $(shell cygpath -m '$(NATIVE_FIXTURES_PATH)' || echo __PATH_CONVERSION_FAILED__)
ifneq (,$(findstring __PATH_CONVERSION_FAILED__,$(NATIVE_BUILD_PATH) $(NATIVE_FIXTURES_PATH)))
$(error Cannot convert native test manifest paths; cygpath is required)
endif
endif
endif
endif

test: build-suites
>@$(TEST_RUN_ENV) "$(abspath $(NATIVE_RUNNER))" --jobs $(NATIVE_TEST_JOBS) $(if $(strip $(SASS_TEST_TIMEOUT)),--timeout "$(SASS_TEST_TIMEOUT)") $(NATIVE_TEST_ARGS)

define NATIVE_MANIFEST
$(NATIVE_BUILD_PATH)
$(NATIVE_FIXTURES_PATH)
$(TEST_WRAP)
$(if $(EXEEXT),$(EXEEXT),none)
$(if $(filter .exe,$(EXEEXT)),$(firstword $(CXX)),-)
$(if $(NATIVE_RUNTIME_DIR),$(NATIVE_RUNTIME_DIR),-)
$(PLUGIN_EXT)
$(NATIVE_TESTS)
endef
build-suites: $(NATIVE_BUILD_BINARIES) $(PLUGIN_FIXTURES) $(NATIVE_RUNNER) $(if $(CMD_SHELL),$(TEST_BUILD_DIR)/cmd_runner.exe)
>$(file >$(TEST_BUILD_DIR)/test-native.manifest,$(NATIVE_MANIFEST))
ifneq ($(CMD_SHELL),)
>@if not exist "$(subst /,\,$(TEST_BUILD_DIR)/runner-logs)" mkdir "$(subst /,\,$(TEST_BUILD_DIR)/runner-logs)"
else
>@mkdir -p "$(TEST_BUILD_DIR)/runner-logs"
endif

$(TEST_BUILD_DIR)/test-native.cpp.o: native_runner.cpp ../utils/progress.hpp | $(TEST_BUILD_DIR)
>$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) $(TEST_COMPILE_LIB_FLAGS) -MMD -MP -c -o "$@" "$(abspath $<)"
$(NATIVE_RUNNER): $(TEST_BUILD_DIR)/test-native.cpp.o $(LIBSASS_TEST_LIB)
>$(CXX) $(CXXFLAGS) $(LDFLAGS) $(if $(filter .exe,$(EXEEXT)),-static) -o "$@" "$<" $(LIBSASS_TEST_LIB) $(TEST_LIBS) $(LDLIBS)

list:
ifneq ($(CMD_SHELL),)
>@$(foreach suite,$(NATIVE_TESTS),echo $(suite) & ) rem
else
>@$(foreach suite,$(NATIVE_TESTS),echo $(suite);)
endif

# One shared prerequisite means one library build, never one per test process.
# External archives are read-only inputs and are never rebuilt here.
ifeq ($(abspath $(LIBSASS_TEST_LIB)),$(abspath ../lib/libsass.a))
ifneq ($(LIBSASS_TEST_READY),1)
library:
>+$(MAKE) -C .. $(if $(filter 1,$(DEBUG)),debug-static,static) SHELL="$(SHELL)" .SHELLFLAGS="$(.SHELLFLAGS)"
$(LIBSASS_TEST_LIB): | library
endif
endif

$(TEST_BUILD_DIR):
ifneq ($(CMD_SHELL),)
>@if not exist "$(subst /,\,$@)" mkdir "$(subst /,\,$@)"
else
>@mkdir -p "$@"
endif

define TEST_CONFIG
CC=$(CC)
CXX=$(CXX)
CPPFLAGS=$(CPPFLAGS)
CFLAGS=$(CFLAGS)
CXXFLAGS=$(CXXFLAGS)
LDFLAGS=$(LDFLAGS)
LDLIBS=$(LDLIBS)
TEST_LIBS=$(TEST_LIBS)
TEST_WRAP=$(TEST_WRAP)
LIBSASS_TEST_LIB=$(abspath $(LIBSASS_TEST_LIB))
endef
$(TEST_BUILD_DIR)/.config: FORCE | $(TEST_BUILD_DIR)
>$(file >$@.new,$(TEST_CONFIG))
ifneq ($(CMD_SHELL),)
>@if exist "$(subst /,\,$@)" (fc /b "$(subst /,\,$@.new)" "$(subst /,\,$@)" >nul & if errorlevel 2 (exit /b 1) else if errorlevel 1 (move /y "$(subst /,\,$@.new)" "$(subst /,\,$@)" >nul) else (del /q "$(subst /,\,$@.new)")) else (move /y "$(subst /,\,$@.new)" "$(subst /,\,$@)" >nul)
else
>@if test -e "$@"; then cmp -s "$@.new" "$@"; status=$$?; \
>  if test $$status -eq 0; then rm -f "$@.new"; \
>  elif test $$status -eq 1; then mv "$@.new" "$@"; \
>  else exit $$status; fi; else mv "$@.new" "$@"; fi
endif
FORCE:

$(BINARIES) $(C_OBJECTS) $(CPP_OBJECTS) $(PLUGIN_FIXTURES): $(TEST_BUILD_DIR)/.config Makefile
# <cassert> can mark the shim as a system include, outside -MMD output.
CPP_ASSERT_TESTS := $(filter-out test_json_release,$(CPP_TESTS)) test_json_library test_harness_cpp
TEST_CPPFLAGS := -include $(abspath test.hpp)
$(addprefix $(TEST_BUILD_DIR)/,$(addsuffix .cpp.o,$(CPP_ASSERT_TESTS))): assertions/assert.h test.hpp
$(TEST_BUILD_DIR)/test_json_release.cpp.o: test.hpp

$(TEST_BUILD_DIR)/%.o: %.c test.h | $(TEST_BUILD_DIR)
>$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $(abspath $<)
$(TEST_BUILD_DIR)/test_external_callable_c.o: test_external_callable.c test.h | $(TEST_BUILD_DIR)
>$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $(abspath $<)

$(addprefix $(TEST_BUILD_DIR)/,$(addsuffix $(EXEEXT),$(C_TESTS))): %$(EXEEXT): %.o $(LIBSASS_TEST_LIB)
>$(CXX) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) $(TEST_LIBS) $(LDLIBS)

$(TEST_BUILD_DIR)/%.cpp.o: %.cpp | $(TEST_BUILD_DIR)
>$(CXX) $(TEST_CPPFLAGS) $(TEST_ASSERT_FLAGS) $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) $(TEST_COMPILE_LIB_FLAGS) -MMD -MP -c -o $@ $(abspath $<)

$(TEST_BUILD_DIR)/%$(EXEEXT): $(TEST_BUILD_DIR)/%.cpp.o $(LIBSASS_TEST_LIB)
>$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) $(TEST_LIBS) $(LDLIBS)

$(TEST_BUILD_DIR)/test_release_queue$(EXEEXT): private override LDFLAGS += $(THREAD_STACK_FLAGS)
$(TEST_BUILD_DIR)/test_runtime_995$(EXEEXT): private override LDFLAGS += $(RUNTIME_WIN_FLAGS)
$(TEST_BUILD_DIR)/test_api_995$(EXEEXT): private override LDFLAGS += $(API_995_FLAGS)
ifneq (,$(findstring mingw,$(TEST_TARGET)))
$(TEST_BUILD_DIR)/test_read_policy_cpp$(EXEEXT): private override LDFLAGS += -static-libstdc++ -static-libgcc -DTEST_POLICY_STATIC_RUNTIME
endif
ifeq ($(TEST_WRAP),yes)
$(TEST_BUILD_DIR)/test_read_policy_cpp$(EXEEXT): private override LDFLAGS += -DTEST_POLICY_WRAP -Wl,--wrap=sass_vfs_acquire,--wrap=sass_vfs_set_byte_limit,--wrap=sass_vfs_set_file_limit
endif
$(TEST_BUILD_DIR)/test_api_followups_faults$(EXEEXT): private override LDFLAGS += $(API_FOLLOWUP_FLAGS)
$(TEST_BUILD_DIR)/test_api_public_reachability$(EXEEXT): private override LDFLAGS += $(API_REALLOC_FLAGS)
$(TEST_BUILD_DIR)/test_hash_entropy_failure$(EXEEXT): private override LDFLAGS += $(HASH_ENTROPY_FLAGS)
$(TEST_BUILD_DIR)/test_runtime_995.cpp.o: private override CPPFLAGS += $(filter -D%,$(RUNTIME_WIN_FLAGS))
$(TEST_BUILD_DIR)/test_api_995.cpp.o: private override CPPFLAGS += $(filter -D%,$(API_995_FLAGS))
$(TEST_BUILD_DIR)/test_read_policy_cpp.cpp.o: private override CPPFLAGS += $(if $(filter yes,$(TEST_WRAP)),-DTEST_POLICY_WRAP) $(if $(findstring mingw,$(TEST_TARGET)),-DTEST_POLICY_STATIC_RUNTIME)
$(TEST_BUILD_DIR)/test_api_followups_faults.cpp.o: private override CPPFLAGS += $(filter -D%,$(API_FOLLOWUP_FLAGS))
$(TEST_BUILD_DIR)/test_api_public_reachability.cpp.o: private override CPPFLAGS += $(filter -D%,$(API_REALLOC_FLAGS))
$(TEST_BUILD_DIR)/test_hash_entropy_failure.cpp.o: private override CPPFLAGS += $(filter -D%,$(HASH_ENTROPY_FLAGS))
$(TEST_BUILD_DIR)/test_native_runner.cpp.o: test_native_runner.cpp native_runner.cpp ../utils/progress.hpp
test_native_runner: $(NATIVE_RUNNER)

# The release-only JSON implementation must retain its disabled assertions.
$(TEST_BUILD_DIR)/test_json_release.cpp.o: test_json_release.cpp | $(TEST_BUILD_DIR)
>$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) $(TEST_COMPILE_LIB_FLAGS) -MMD -MP -c -o $@ $(abspath $<)
$(TEST_BUILD_DIR)/test_json$(EXEEXT) $(TEST_BUILD_DIR)/test_json_release$(EXEEXT): $(TEST_BUILD_DIR)/%$(EXEEXT): $(TEST_BUILD_DIR)/%.cpp.o
>$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(TEST_LIBS) $(LDLIBS)
ifeq ($(TEST_WRAP),yes)
$(TEST_BUILD_DIR)/test_json_library.cpp.o: test_json.cpp | $(TEST_BUILD_DIR)
>$(CXX) $(TEST_CPPFLAGS) $(TEST_ASSERT_FLAGS) $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) $(TEST_COMPILE_LIB_FLAGS) $(filter -D%,$(JSON_WRAP_FLAGS)) -MMD -MP -c -o $@ $(abspath $<)
$(TEST_BUILD_DIR)/test_json_library$(EXEEXT): $(TEST_BUILD_DIR)/test_json_library.cpp.o $(LIBSASS_TEST_LIB)
>$(CXX) $(CXXFLAGS) $(LDFLAGS) $(JSON_WRAP_FLAGS) -o $@ $< $(LIBSASS_TEST_LIB) $(TEST_LIBS) $(LDLIBS)
else
test_json_library:
>@echo [SUITE SKIP] test_json_library: GNU linker allocation wrapping unavailable, TEST_WRAP=$(TEST_WRAP)
endif

$(TEST_BUILD_DIR)/plugin-fixtures:
ifneq ($(CMD_SHELL),)
>@if not exist "$(subst /,\,$@)" mkdir "$(subst /,\,$@)"
else
>@mkdir -p "$@"
endif
$(TEST_BUILD_DIR)/plugin-fixtures/fixture.$(PLUGIN_EXT): plugin_fixture.c | $(TEST_BUILD_DIR)/plugin-fixtures
>$(CC) $(CPPFLAGS) $(CFLAGS) $(PLUGIN_FLAGS) $(LDFLAGS) -o $@ $< $(LDLIBS)
$(TEST_BUILD_DIR)/plugin-fixtures/no-version.$(PLUGIN_EXT): plugin_fixture.c | $(TEST_BUILD_DIR)/plugin-fixtures
>$(CC) $(CPPFLAGS) $(CFLAGS) $(PLUGIN_FLAGS) $(LDFLAGS) -DTEST_PLUGIN_NO_VERSION -o $@ $< $(LDLIBS)
$(TEST_BUILD_DIR)/test_plugin_loading$(EXEEXT): private override LDLIBS += $(PLUGIN_LIBS)
test_plugin_loading: $(PLUGIN_FIXTURES)

# Individual targets retain their existing private working directories and logs.
RUN_TESTS := $(filter-out test_harness,$(NATIVE_TESTS))
ifneq ($(TEST_WRAP),yes)
RUN_TESTS := $(filter-out test_json_library,$(RUN_TESTS))
endif
ifneq ($(CMD_SHELL),)
$(TEST_BUILD_DIR)/cmd_runner.exe: cmd_runner.c $(TEST_BUILD_DIR)/.config Makefile | $(TEST_BUILD_DIR)
>$(CC) -std=c99 -O2 -o "$@" "$<"
$(RUN_TESTS): %: $(TEST_BUILD_DIR)/%$(EXEEXT) $(TEST_BUILD_DIR)/cmd_runner.exe
>@if not exist "$(subst /,\,$(TEST_BUILD_DIR)/run/$@)" mkdir "$(subst /,\,$(TEST_BUILD_DIR)/run/$@)"
>@xcopy /e /h /i /y /q "module-comment-fixtures" "$(subst /,\,$(TEST_BUILD_DIR)/run/$@/module-comment-fixtures)"
>@"$(abspath $(TEST_BUILD_DIR)/cmd_runner.exe)" run "$(firstword $(CXX))" "$(TEST_RUNTIME_PATH)" "$@" "$(abspath $(TEST_BUILD_DIR)/run/$@)" "$(abspath $<)" $(if $(filter test_plugin_loading,$@),$(foreach fixture,$(PLUGIN_FIXTURES),"$(abspath $(fixture))"))
else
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
endif

# Preserve the old spelling without executing the same program twice.
test_string_utils: test_util_string

$(TEST_BUILD_DIR)/test_harness.c.o: harness_selftest.c test.h | $(TEST_BUILD_DIR)
>$(CC) $(CPPFLAGS) $(CFLAGS) -DNDEBUG $(LDFLAGS) $(filter -pthread -pthreads -fopenmp,$(LDLIBS)) -MMD -MP -c -o $@ $(abspath $<)
$(TEST_BUILD_DIR)/test_harness$(EXEEXT): $(TEST_BUILD_DIR)/test_harness.c.o
>$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $< $(LDLIBS)
$(TEST_BUILD_DIR)/test_harness_cpp.cpp.o: harness_selftest.cpp assertions/assert.h test.hpp | $(TEST_BUILD_DIR)
>$(CXX) $(TEST_CPPFLAGS) $(TEST_ASSERT_FLAGS) $(CPPFLAGS) $(CXXFLAGS) -DNDEBUG $(LDFLAGS) $(TEST_COMPILE_LIB_FLAGS) -MMD -MP -c -o $@ $(abspath $<)
$(TEST_BUILD_DIR)/test_harness_cpp$(EXEEXT): $(TEST_BUILD_DIR)/test_harness_cpp.cpp.o
>$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(TEST_LIBS) $(LDLIBS)
ifneq ($(CMD_SHELL),)
test_harness: $(TEST_BUILD_DIR)/test_harness$(EXEEXT) $(TEST_BUILD_DIR)/test_harness_cpp$(EXEEXT) $(TEST_BUILD_DIR)/cmd_runner.exe
>@"$(abspath $(TEST_BUILD_DIR)/cmd_runner.exe)" harness "$(firstword $(CXX))" "$(TEST_RUNTIME_PATH)" "$(abspath $(TEST_BUILD_DIR))" "$(abspath $<)" "$(abspath $(TEST_BUILD_DIR)/test_harness_cpp$(EXEEXT))"
else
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
endif

clean:
ifneq ($(CMD_SHELL),)
>@if exist "$(subst /,\,$(TEST_BUILD_DIR))" rmdir /s /q "$(subst /,\,$(TEST_BUILD_DIR))"
else
>rm -rf "$(TEST_BUILD_DIR)"
endif

-include $(wildcard $(TEST_BUILD_DIR)/*.d)
