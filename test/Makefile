CXX ?= c++

CXXFLAGS := -I ../include/ -I ../src/ -g -O1 -fno-omit-frame-pointer

LIBSASS_CPPSTD ?= c++11
CXXFLAGS += -std=$(LIBSASS_CPPSTD)
LDFLAGS  += -std=$(LIBSASS_CPPSTD)
LIBSASS_TEST_LIB ?= ../lib/libsass.a

PLUGIN_EXT := so
PLUGIN_FLAGS := -shared -fPIC
PLUGIN_LIBS := -ldl
JSON_WRAP_FLAGS := -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free
API_REALLOC_FLAGS := -DTEST_API_WRAP_REALLOC -Wl,--wrap=realloc
HASH_ENTROPY_FLAGS := -DTEST_HASH_ENTROPY_FAILURE -Wl,--wrap=_ZNSt13random_device9_M_getvalEv
ifeq ($(OS),Windows_NT)
ifeq (,$(findstring /cygdrive/,$(PATH)))
PLUGIN_EXT := dll
PLUGIN_FLAGS := -shared
PLUGIN_LIBS :=
RUNTIME_WIN_FLAGS := -DTEST_RUNTIME_WIN_FAILURES -Wl,--wrap=__imp_ReadFile,--wrap=__imp__wgetcwd,--wrap=free
API_995_FLAGS := -static-libstdc++ -static-libgcc -DTEST_API_995_STATIC_RUNTIME -DTEST_API_995_WRAP_WRITE -Wl,--wrap=write
API_FOLLOWUP_FLAGS := -static-libstdc++ -static-libgcc -DTEST_FOLLOWUP_GNU_WRAP -Wl,--wrap=sass_free_memory,--wrap=write
endif
else
ifeq ($(shell uname -s),Darwin)
PLUGIN_EXT := dylib
PLUGIN_FLAGS := -dynamiclib -fPIC
PLUGIN_LIBS :=
JSON_WRAP_FLAGS :=
API_REALLOC_FLAGS :=
HASH_ENTROPY_FLAGS :=
endif
ifneq (,$(filter FreeBSD OpenBSD,$(shell uname -s)))
PLUGIN_LIBS :=
endif
endif

test: test_shared_ptr test_string_utils test_memory_allocator test_scanner_string test_release_queue test_allocator_containers test_units test_string_views test_scope_guard_semantics test_calc_names test_interpolation_buffer test_math_pow test_math_trig test_external_callable test_external_callable_c test_public_api_values test_public_api_compiler test_public_api_color test_public_api_options test_public_api_callbacks test_json_tree test_ast_value_operations test_ast_selector_operations test_public_api_lifecycle test_diagnostic_visitors test_builtin_function_edges test_compiler_edge_errors test_runtime_helpers test_plugin_loading test_parser_eval_reachability test_builtin_reachability test_visitor_reachability test_public_api_failures test_json_library test_builtin_internal_states test_public_api_callback_exceptions test_runtime_public_reachability test_eval_public_reachability test_parser_public_reachability test_selector_public_reachability test_internal_public_reachability test_api_public_reachability test_runtime_995 test_hash_seed_zero test_hash_entropy_failure test_eval_995 test_parser_995 test_ast_995 test_api_995 test_hash_mutation test_offset test_source_data test_json_release test_public_api_followups test_api_followups_faults test_selector_followups test_iterator_bounds test_map_followups test_color_followups

test_color_followups: build/test_color_followups
	build/test_color_followups

build/test_color_followups: test_color_followups.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

test_iterator_bounds: build/test_iterator_bounds
	build/test_iterator_bounds

test_map_followups: build/test_map_followups
	build/test_map_followups


build/test_iterator_bounds: test_iterator_bounds.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_map_followups.o: test_map_followups.c $(LIBSASS_TEST_LIB) | build
	$(CC) -I ../include/ -I ../src/ -g -O1 -std=c99 -c -o $@ $<

build/test_map_followups: build/test_map_followups.o $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

test_public_api_followups: build/test_public_api_followups
	build/test_public_api_followups

test_api_followups_faults: build/test_api_followups_faults
	build/test_api_followups_faults

test_selector_followups: build/test_selector_followups
	build/test_selector_followups

build/test_public_api_followups.o: test_public_api_followups.c $(LIBSASS_TEST_LIB) | build
	$(CC) -I ../include/ -I ../src/ -g -O1 -std=c99 -c -o $@ $<

build/test_public_api_followups: build/test_public_api_followups.o $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_api_followups_faults: test_api_followups_faults.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $(API_FOLLOWUP_FLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_selector_followups: test_selector_followups.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

test_json_release: build/test_json_release
	build/test_json_release

build/test_json_release: test_json_release.cpp ../src/json.cpp ../src/json.hpp | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $<

.PHONY: test_json_release test_public_api_followups test_api_followups_faults test_selector_followups test_iterator_bounds test_map_followups test_color_followups

test_parser_eval_reachability: build/test_parser_eval_reachability
	build/test_parser_eval_reachability

test_builtin_reachability: build/test_builtin_reachability
	build/test_builtin_reachability

test_builtin_internal_states: build/test_builtin_internal_states
	build/test_builtin_internal_states

test_public_api_callback_exceptions: build/test_public_api_callback_exceptions
	build/test_public_api_callback_exceptions

test_runtime_public_reachability: build/test_runtime_public_reachability
	build/test_runtime_public_reachability

test_eval_public_reachability: build/test_eval_public_reachability
	build/test_eval_public_reachability

test_parser_public_reachability: build/test_parser_public_reachability
	build/test_parser_public_reachability

test_selector_public_reachability: build/test_selector_public_reachability
	build/test_selector_public_reachability

test_internal_public_reachability: build/test_internal_public_reachability
	build/test_internal_public_reachability

test_api_public_reachability: build/test_api_public_reachability
	build/test_api_public_reachability

test_runtime_995: build/test_runtime_995
	build/test_runtime_995

test_hash_seed_zero: build/test_hash_seed_zero
	build/test_hash_seed_zero

test_hash_entropy_failure: build/test_hash_entropy_failure
	build/test_hash_entropy_failure

test_eval_995: build/test_eval_995
	build/test_eval_995

test_parser_995: build/test_parser_995
	build/test_parser_995

test_ast_995: build/test_ast_995
	build/test_ast_995

test_api_995: build/test_api_995
	build/test_api_995
	build/test_api_995 --pwd-only

.PHONY: test_builtin_internal_states test_public_api_callback_exceptions test_runtime_public_reachability test_eval_public_reachability test_parser_public_reachability test_selector_public_reachability test_internal_public_reachability test_api_public_reachability test_runtime_995 test_hash_seed_zero test_hash_entropy_failure test_eval_995 test_parser_995 test_ast_995 test_api_995

test_visitor_reachability: build/test_visitor_reachability
	build/test_visitor_reachability

test_public_api_failures: build/test_public_api_failures
	build/test_public_api_failures

test_ast_value_operations: build/test_ast_value_operations
	build/test_ast_value_operations

test_ast_selector_operations: build/test_ast_selector_operations
	build/test_ast_selector_operations

test_public_api_lifecycle: build/test_public_api_lifecycle
	build/test_public_api_lifecycle

test_diagnostic_visitors: build/test_diagnostic_visitors
	build/test_diagnostic_visitors

test_builtin_function_edges: build/test_builtin_function_edges
	build/test_builtin_function_edges

test_compiler_edge_errors: build/test_compiler_edge_errors
	build/test_compiler_edge_errors

test_runtime_helpers: build/test_runtime_helpers
	build/test_runtime_helpers

test_plugin_loading: build/test_plugin_loading build/plugin-fixtures/fixture.$(PLUGIN_EXT) build/plugin-fixtures/no-version.$(PLUGIN_EXT)
	build/test_plugin_loading build/plugin-fixtures/fixture.$(PLUGIN_EXT) build/plugin-fixtures/no-version.$(PLUGIN_EXT)

test_external_callable: build/test_external_callable
	build/test_external_callable

test_external_callable_c: build/test_external_callable_c
	build/test_external_callable_c

test_public_api_values: build/test_public_api_values
	build/test_public_api_values

test_public_api_compiler: build/test_public_api_compiler
	build/test_public_api_compiler

test_public_api_color: build/test_public_api_color
	build/test_public_api_color

test_public_api_options: build/test_public_api_options
	build/test_public_api_options

test_public_api_callbacks: build/test_public_api_callbacks
	build/test_public_api_callbacks

test_json_tree: build/test_json_tree
	build/test_json_tree

test_math_pow: build/test_math_pow
	build/test_math_pow

test_math_trig: build/test_math_trig
	build/test_math_trig

test_interpolation_buffer: build/test_interpolation_buffer
	build/test_interpolation_buffer

test_calc_names: build/test_calc_names
	build/test_calc_names

test_scope_guard_semantics: build/test_scope_guard_semantics
	build/test_scope_guard_semantics

test_memory_allocator: build/test_memory_allocator
	build/test_memory_allocator

test_shared_ptr: build/test_shared_ptr
	build/test_shared_ptr

test_util_string: test_string_utils

test_ordered_map: build/test_ordered_map
	build/test_ordered_map

test_character: build/test_character
	build/test_character

test_string_utils: build/test_string_utils
	build/test_string_utils

test_source_data: build/test_source_data
	build/test_source_data

test_scanner_string: build/test_scanner_string
	build/test_scanner_string

test_string_views: build/test_string_views
	build/test_string_views

test_release_queue: build/test_release_queue
	build/test_release_queue

test_allocator_containers: build/test_allocator_containers
	build/test_allocator_containers

test_offset: build/test_offset
	build/test_offset

test_units: build/test_units
	build/test_units

test_hash_mutation: build/test_hash_mutation
	build/test_hash_mutation

test_crc: build/test_crc
	build/test_crc

test_utf8: build/test_utf8
	build/test_utf8

test_robin: build/test_robin
	build/test_robin

test_json: build/test_json
	build/test_json

ifneq ($(strip $(JSON_WRAP_FLAGS)),)
test_json_library: build/test_json_library
	build/test_json_library

build/test_json_library: test_json.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -DTEST_JSON_LIBRARY -o $@ $< $(LIBSASS_TEST_LIB) $(JSON_WRAP_FLAGS) -pthread
else
test_json_library:
	@echo "GNU linker allocation wrapping unavailable; skipping linked JSON allocation-failure test"
endif

test_base64: build/test_base64
	build/test_base64

build:
	@mkdir build

build/test_memory_allocator: test_memory_allocator.cpp ../src/memory_allocator.cpp | build
	$(CXX) $(CXXFLAGS) -pthread ../src/memory_allocator.cpp -o $@ test_memory_allocator.cpp

build/test_math_pow: test_math_pow.cpp ../src/capi_sass.hpp | build
	$(CXX) $(CXXFLAGS) -o $@ $<

build/test_math_trig: test_math_trig.cpp ../src/capi_sass.hpp | build
	$(CXX) $(CXXFLAGS) -o $@ $<

build/test_scope_guard_semantics: test_scope_guard_semantics.cpp | build
	$(CXX) $(CXXFLAGS) -o $@ $<

build/test_calc_names: test_calc_names.cpp ../src/calc_names.hpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_interpolation_buffer: test_interpolation_buffer.cpp ../src/interpolation.hpp build
	$(CXX) $(CXXFLAGS) -o $@ $<

build/test_shared_ptr: test_shared_ptr.cpp ../src/shared_ptr.cpp ../src/shared_ptr.hpp ../src/memory_allocator.cpp | build
	$(CXX) $(CXXFLAGS) ../src/memory_allocator.cpp ../src/shared_ptr.cpp -o $@ $<

build/test_ordered_map: test_ordered_map.cpp ../src/memory/shared_ptr.cpp | build
	$(CXX) $(CXXFLAGS) ../src/memory/allocator.cpp -o build/test_ordered_map test_ordered_map.cpp

build/test_character: test_character.cpp ../src/character.cpp | build
	$(CXX) $(CXXFLAGS) ../src/memory/allocator.cpp ../src/character.cpp -o build/test_character test_character.cpp

build/test_string_utils: test_util_string.cpp ../src/string_utils.cpp ../src/string_utils.hpp ../src/character.hpp | build
	$(CXX) $(CXXFLAGS) -o $@ test_util_string.cpp ../src/character.cpp ../src/string_utils.cpp

build/test_source_data: test_source_data.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_offset: test_offset.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_units: test_units.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_external_callable: test_external_callable.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_external_callable_c.o: test_external_callable.c $(LIBSASS_TEST_LIB) | build
	$(CC) -I ../include/ -I ../src/ -g -O1 -std=c99 -c -o $@ $<

build/test_external_callable_c: build/test_external_callable_c.o $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_public_api_values.o: test_public_api_values.c $(LIBSASS_TEST_LIB) | build
	$(CC) -I ../include/ -I ../src/ -g -O1 -std=c99 -c -o $@ $<

build/test_public_api_values: build/test_public_api_values.o $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_public_api_compiler.o: test_public_api_compiler.c $(LIBSASS_TEST_LIB) | build
	$(CC) -I ../include/ -I ../src/ -g -O1 -std=c99 -c -o $@ $<

build/test_public_api_compiler: build/test_public_api_compiler.o $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_public_api_color.o: test_public_api_color.c $(LIBSASS_TEST_LIB) | build
	$(CC) -I ../include/ -I ../src/ -g -O1 -std=c99 -c -o $@ $<

build/test_public_api_color: build/test_public_api_color.o $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_public_api_options.o: test_public_api_options.c $(LIBSASS_TEST_LIB) | build
	$(CC) -I ../include/ -I ../src/ -g -O1 -std=c99 -c -o $@ $<

build/test_public_api_options: build/test_public_api_options.o $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_public_api_callbacks.o: test_public_api_callbacks.c $(LIBSASS_TEST_LIB) | build
	$(CC) -I ../include/ -I ../src/ -g -O1 -std=c99 -c -o $@ $<

build/test_public_api_callbacks: build/test_public_api_callbacks.o $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_json_tree: test_json_tree.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_ast_value_operations: test_ast_value_operations.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_ast_selector_operations: test_ast_selector_operations.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_diagnostic_visitors: test_diagnostic_visitors.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_builtin_function_edges: test_builtin_function_edges.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_runtime_helpers: test_runtime_helpers.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_runtime_public_reachability: test_runtime_public_reachability.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_runtime_995: test_runtime_995.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $(RUNTIME_WIN_FLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_hash_seed_zero: test_hash_seed_zero.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_hash_entropy_failure: test_hash_entropy_failure.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $(HASH_ENTROPY_FLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_eval_995: test_eval_995.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_parser_995.o: test_parser_995.c $(LIBSASS_TEST_LIB) | build
	$(CC) -I ../include/ -I ../src/ -g -O1 -std=c99 -c -o $@ $<

build/test_parser_995: build/test_parser_995.o $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_ast_995: test_ast_995.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_api_995: test_api_995.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $(API_995_FLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_eval_public_reachability: test_eval_public_reachability.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_parser_public_reachability.o: test_parser_public_reachability.c $(LIBSASS_TEST_LIB) | build
	$(CC) -I ../include/ -I ../src/ -g -O1 -std=c99 -c -o $@ $<

build/test_parser_public_reachability: build/test_parser_public_reachability.o $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_selector_public_reachability: test_selector_public_reachability.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_internal_public_reachability: test_internal_public_reachability.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_api_public_reachability: test_api_public_reachability.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $(API_REALLOC_FLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_builtin_reachability: test_builtin_reachability.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_builtin_internal_states: test_builtin_internal_states.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_public_api_callback_exceptions: test_public_api_callback_exceptions.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_visitor_reachability: test_visitor_reachability.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_parser_eval_reachability.o: test_parser_eval_reachability.c $(LIBSASS_TEST_LIB) | build
	$(CC) -I ../include/ -I ../src/ -g -O1 -std=c99 -c -o $@ $<

build/test_parser_eval_reachability: build/test_parser_eval_reachability.o $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_public_api_failures.o: test_public_api_failures.c $(LIBSASS_TEST_LIB) | build
	$(CC) -I ../include/ -I ../src/ -g -O1 -std=c99 -c -o $@ $<

build/test_public_api_failures: build/test_public_api_failures.o $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_public_api_lifecycle.o: test_public_api_lifecycle.c $(LIBSASS_TEST_LIB) | build
	$(CC) -I ../include/ -I ../src/ -g -O1 -std=c99 -c -o $@ $<

build/test_public_api_lifecycle: build/test_public_api_lifecycle.o $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_compiler_edge_errors.o: test_compiler_edge_errors.c $(LIBSASS_TEST_LIB) | build
	$(CC) -I ../include/ -I ../src/ -g -O1 -std=c99 -c -o $@ $<

build/test_compiler_edge_errors: build/test_compiler_edge_errors.o $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_plugin_loading: test_plugin_loading.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread $(PLUGIN_LIBS)

build/plugin-fixtures: | build
	@mkdir $@

build/plugin-fixtures/fixture.$(PLUGIN_EXT): plugin_fixture.c | build/plugin-fixtures
	$(CC) $(CFLAGS) $(PLUGIN_FLAGS) -std=c99 -o $@ $<

build/plugin-fixtures/no-version.$(PLUGIN_EXT): plugin_fixture.c | build/plugin-fixtures
	$(CC) $(CFLAGS) $(PLUGIN_FLAGS) -std=c99 -DTEST_PLUGIN_NO_VERSION -o $@ $<

build/test_hash_mutation: test_hash_mutation.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_scanner_string: test_scanner_string.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_string_views: test_string_views.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_release_queue: test_release_queue.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_allocator_containers: test_allocator_containers.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

build/test_crc: test_crc.cpp ../src/md5.hpp | build
	$(CXX) $(CXXFLAGS) -o $@ $<

build/test_utf8: test_utf8.cpp ../src/utf8/checked.h ../src/utf8/unchecked.h ../src/utf8/core.h | build
	$(CXX) $(CXXFLAGS) -o $@ $<

build/test_robin: test_robin.cpp ../src/tessil/robin_set.h ../src/tessil/robin_hash.h ../src/tessil/robin_growth_policy.h | build
	$(CXX) $(CXXFLAGS) -o $@ $<

build/test_json: test_json.cpp ../src/json.cpp ../src/json.hpp | build
	$(CXX) $(CXXFLAGS) -o $@ $<

build/test_base64: test_base64.cpp ../src/cencode.cpp ../src/b64/cencode.hpp ../src/b64/encode.hpp | build
	$(CXX) $(CXXFLAGS) -o $@ test_base64.cpp ../src/cencode.cpp

../lib/libsass.a:
	$(MAKE) -C .. static

clean: | build
	rm -rf build

.PHONY: test test_external_callable test_external_callable_c test_public_api_values test_public_api_compiler test_public_api_color test_public_api_options test_public_api_callbacks test_json_tree test_ast_value_operations test_ast_selector_operations test_public_api_lifecycle test_diagnostic_visitors test_builtin_function_edges test_compiler_edge_errors test_runtime_helpers test_plugin_loading test_parser_eval_reachability test_builtin_reachability test_visitor_reachability test_public_api_failures test_math_pow test_math_trig test_shared_ptr test_memory_allocator test_ordered_map test_string_utils test_util_string test_source_data test_scanner_string test_release_queue test_allocator_containers test_offset test_hash_mutation test_crc test_utf8 test_robin test_json test_json_library test_base64 test_scope_guard_semantics clean
