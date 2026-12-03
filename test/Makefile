CXX ?= c++

CXXFLAGS := -I ../include/ -I ../src/ -g -O1 -fno-omit-frame-pointer

LIBSASS_CPPSTD ?= c++11
CXXFLAGS += -std=$(LIBSASS_CPPSTD)
LDFLAGS  += -std=$(LIBSASS_CPPSTD)
LIBSASS_TEST_LIB ?= ../lib/libsass.a

test: test_shared_ptr test_string_utils test_memory_allocator test_scanner_string test_release_queue test_allocator_containers test_units test_string_views test_scope_guard_semantics test_calc_names test_interpolation_buffer test_math_pow test_math_trig test_external_callable test_external_callable_c test_public_api_values test_public_api_compiler test_public_api_color test_public_api_options test_public_api_callbacks test_json_tree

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

test_lurlparser: build/test_lurlparser
	build/test_lurlparser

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

build/test_source_data: test_source_data.cpp ../src/source.cpp ../src/offset.cpp ../src/position.cpp | build
	$(CXX) $(CXXFLAGS) ../src/memory/allocator.cpp ../src/randomize.cpp -o build/test_source_data test_source_data.cpp ../src/source.cpp ../src/source_span.cpp ../src/source_state.cpp ../src/offset.cpp ../src/position.cpp

build/test_lurlparser: test_lurlparser.cpp ../src/LUrlParser/LUrlParser.cpp | build
	$(CXX) $(CXXFLAGS) -o build/test_lurlparser test_lurlparser.cpp ../src/LUrlParser/LUrlParser.cpp

build/test_offset: test_offset.cpp ../src/offset.cpp | build
	$(CXX) $(CXXFLAGS) ../src/memory/allocator.cpp -o build/test_offset test_offset.cpp ../src/offset.cpp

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

build/test_hash_mutation: test_hash_mutation.cpp $(LIBSASS_TEST_LIB) | build
	$(CXX) $(CXXFLAGS) -o $@ $< $(LIBSASS_TEST_LIB) -pthread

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

.PHONY: test test_external_callable test_external_callable_c test_public_api_values test_public_api_compiler test_public_api_color test_public_api_options test_public_api_callbacks test_json_tree test_math_pow test_math_trig test_shared_ptr test_memory_allocator test_ordered_map test_string_utils test_util_string test_source_data test_scanner_string test_release_queue test_allocator_containers test_lurlparser test_offset test_hash_mutation test_crc test_utf8 test_robin test_json test_base64 test_scope_guard_semantics clean
