cmake_minimum_required(VERSION 3.15)
project(LibSass LANGUAGES C CXX)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
find_package(Threads REQUIRED)

option(BUILD_SHARED_LIBS "Build LibSass as a shared library" OFF)
option(LIBSASS_BUILD_TOOLS "Build the HRX utility and native spec runner" OFF)
option(LIBSASS_BUILD_NATIVE_TESTS "Build and register the native test aggregate" OFF)
set(LIBSASS_PACKAGE_VERSION "" CACHE STRING "Numeric package version for versioned find_package requests")
set(LIBSASS_VERSION "" CACHE STRING "Version string reported by libsass_version() (empty selects Git or VERSION)")

if(NOT LIBSASS_VERSION)
  find_package(Git QUIET)
  if(GIT_FOUND AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git")
    execute_process(COMMAND "${GIT_EXECUTABLE}" describe --abbrev=4 --dirty --always --tags
      WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
      OUTPUT_VARIABLE _libsass_version OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  endif()
  if(NOT _libsass_version AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" _libsass_version)
    string(STRIP "${_libsass_version}" _libsass_version)
  endif()
  if(NOT _libsass_version)
    set(_libsass_version "[na]")
  endif()
else()
  set(_libsass_version "${LIBSASS_VERSION}")
endif()
string(REPLACE "\\" "\\\\" _libsass_version "${_libsass_version}")
string(REPLACE "\"" "\\\"" _libsass_version "${_libsass_version}")

# Keep this list in sync with Makefile.conf.
set(_libsass_sources
  eval_modules.cpp eval_css.cpp ast.cpp ast_css.cpp ast_nodes.cpp ast_values.cpp
  ast_colors.cpp ast_supports.cpp ast_callables.cpp ast_statements.cpp
  ast_expressions.cpp ast_sel_cmp.cpp ast_sel_unify.cpp ast_sel_super.cpp
  ast_sel_weave.cpp ast_selectors.cpp memory_allocator.cpp modules.cpp constants.cpp
  compiler.cpp col_channel.cpp col_spaces.cpp fn_meta.cpp fn_maps.cpp fn_math.cpp
  fn_lists.cpp fn_colors.cpp fn_texts.cpp fn_selectors.cpp color_maps.cpp
  environment.cpp ast_fwd_decl.cpp file.cpp import.cpp string_utils.cpp logger.cpp
  strings.cpp json.cpp units.cpp plugins.cpp source.cpp source_offset.cpp
  calculation.cpp calc_names.cpp css_clone.cpp css_every.cpp css_imported.cpp
  css_invisible.cpp sel_any.cpp sel_bogus.cpp sel_useless.cpp sel_invisible.cpp
  expr_to_calc.cpp expression.cpp eval.cpp randomize.cpp cssize.cpp extender.cpp
  extension.cpp stylesheet.cpp interpolation.cpp parser.cpp parser_css.cpp
  parser_base.cpp parser_scss.cpp parser_sass.cpp parser_selector.cpp
  parser_stylesheet.cpp parser_expression.cpp parser_media_query.cpp
  parser_at_root_query.cpp parser_keyframe_selector.cpp output.cpp inspect.cpp
  terminal.cpp emitter.cpp scanner_string.cpp remove_placeholders.cpp
  replace_expressions.cpp capi_sass.cpp capi_error.cpp capi_getopt.cpp capi_hrx.cpp
  capi_vfs.cpp capi_traces.cpp capi_import.cpp capi_importer.cpp capi_compiler.cpp
  capi_variable.cpp capi_function.cpp capi_values.cpp character.cpp source_map.cpp
  source_state.cpp source_span.cpp exceptions.cpp shared_ptr.cpp unicode.cpp cencode.cpp)
list(TRANSFORM _libsass_sources PREPEND "src/")
add_library(libsass ${_libsass_sources})
add_library(LibSass::LibSass ALIAS libsass)
set_target_properties(libsass PROPERTIES EXPORT_NAME LibSass CXX_STANDARD 11 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
  set_target_properties(libsass PROPERTIES OUTPUT_NAME sass)
endif()
target_include_directories(libsass PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
  PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_definitions(libsass PRIVATE "LIBSASS_VERSION=\"${_libsass_version}\"")
target_link_libraries(libsass PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
if(WIN32 AND BUILD_SHARED_LIBS)
  target_compile_definitions(libsass PRIVATE ADD_EXPORTS)
endif()

if(LIBSASS_BUILD_TOOLS)
  add_executable(hrx-util utils/hrx.cpp)
  target_link_libraries(hrx-util PRIVATE LibSass::LibSass)
  target_compile_features(hrx-util PRIVATE cxx_std_11)
  add_executable(test-specs utils/sass_spec.cpp)
  target_include_directories(test-specs PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_compile_features(test-specs PRIVATE cxx_std_11)
  target_link_libraries(test-specs PRIVATE LibSass::LibSass Threads::Threads)
  if(WIN32 AND BUILD_SHARED_LIBS)
    target_sources(test-specs PRIVATE src/terminal.cpp)
  endif()
  include(CTest)
  if(BUILD_TESTING)
    add_test(NAME spec-runner-selftest COMMAND test-specs --root "${CMAKE_CURRENT_SOURCE_DIR}/test/spec-runner-fixtures" --jobs 4)
  endif()
endif()

if(LIBSASS_BUILD_NATIVE_TESTS)
  if(BUILD_SHARED_LIBS)
    message(FATAL_ERROR "Native tests require a static LibSass build (BUILD_SHARED_LIBS=OFF)")
  endif()
  include(CTest)
  if(NOT BUILD_TESTING)
    message(FATAL_ERROR "LIBSASS_BUILD_NATIVE_TESTS requires BUILD_TESTING=ON")
  endif()
  include(test/NativeTests.cmake)
endif()

install(TARGETS libsass EXPORT LibSassTargets
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR} FILES_MATCHING PATTERN "*.h")
set(_libsass_config_dir "${CMAKE_INSTALL_LIBDIR}/cmake/LibSass")
install(EXPORT LibSassTargets NAMESPACE LibSass:: DESTINATION "${_libsass_config_dir}")
configure_package_config_file(cmake/LibSassConfig.cmake.in
  "${CMAKE_CURRENT_BINARY_DIR}/LibSassConfig.cmake" INSTALL_DESTINATION "${_libsass_config_dir}")
if(NOT LIBSASS_PACKAGE_VERSION STREQUAL "")
  if(NOT LIBSASS_PACKAGE_VERSION MATCHES "^[0-9]+(\\.[0-9]+)?(\\.[0-9]+)?(\\.[0-9]+)?$")
    message(FATAL_ERROR "LIBSASS_PACKAGE_VERSION must be a numeric version with up to four components")
  endif()
  write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/LibSassConfigVersion.cmake"
    VERSION "${LIBSASS_PACKAGE_VERSION}" COMPATIBILITY ExactVersion)
else()
  configure_file(cmake/LibSassConfigVersionUnknown.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/LibSassConfigVersion.cmake" @ONLY)
endif()
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/LibSassConfig.cmake"
  "${CMAKE_CURRENT_BINARY_DIR}/LibSassConfigVersion.cmake" DESTINATION "${_libsass_config_dir}")
