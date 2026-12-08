#include "../src/plugins.hpp"
#include "../src/compiler.hpp"
#include "../src/file.hpp"
#include "../src/randomize.hpp"

#include <cassert>
#include <cstring>
#include <iostream>
#include <sstream>

#ifndef _WIN32
#include <dlfcn.h>
#endif

int main(int argc, char** argv)
{
  TEST_BEGIN();
  libsass_test::run_case("plugin loading validates compatibility and reports failures", [&] {
  assert(argc == 3);
  const sass::string path = Sass::File::rel2abs(argv[1], Sass::get_pwd(), Sass::get_pwd());
#ifdef _WIN32
  HMODULE handle = LoadLibraryA(path.c_str());
  assert(handle != nullptr);
  typedef void (*SetVersion)(const char*);
  typedef int (*GetInitializations)();
  typedef uint32_t (*GetSeed)();
  SetVersion set_version = reinterpret_cast<SetVersion>(GetProcAddress(handle, "fixture_set_version"));
  GetInitializations get_initializations = reinterpret_cast<GetInitializations>(GetProcAddress(handle, "fixture_get_initializations"));
  GetSeed get_seed = reinterpret_cast<GetSeed>(GetProcAddress(handle, "fixture_get_seed"));
#else
  void* handle = dlopen(path.c_str(), RTLD_NOW);
  assert(handle != nullptr);
  typedef void (*SetVersion)(const char*);
  typedef int (*GetInitializations)();
  typedef uint32_t (*GetSeed)();
  SetVersion set_version = reinterpret_cast<SetVersion>(dlsym(handle, "fixture_set_version"));
  GetInitializations get_initializations = reinterpret_cast<GetInitializations>(dlsym(handle, "fixture_get_initializations"));
  GetSeed get_seed = reinterpret_cast<GetSeed>(dlsym(handle, "fixture_get_seed"));
#endif
  assert(set_version && get_initializations && get_seed);
  Sass::Compiler compiler;
  Sass::Plugins plugins(compiler);
  set_version(nullptr);
  assert(!plugins.load_plugin(path));
  set_version("incompatible-test-version");
  assert(!plugins.load_plugin(path));
  assert(get_initializations() == 0);
  set_version("[na]");
  assert(!plugins.load_plugin(path));
  set_version(libsass_version());
  if (std::strcmp(libsass_version(), "[na]") != 0) {
    assert(plugins.load_plugin(path));
    assert(get_initializations() == 1);
    assert(get_seed() == Sass::getHashSeed());
    assert(plugins.load_plugins(Sass::File::dir_name(path)) >= 1);
    assert(get_initializations() == 2);
  }
  assert(plugins.load_plugins(path + "/missing/") == 0);
  std::ostringstream errors;
  std::streambuf* previous = std::cerr.rdbuf(errors.rdbuf());
  const bool missing_export = plugins.load_plugin(argv[2]);
  const bool loaded = plugins.load_plugin(path + ".does-not-exist");
#ifdef _WIN32
  const size_t invalid_path = plugins.load_plugins(sass::string(1, static_cast<char>(0x80)));
#endif
  std::cerr.rdbuf(previous);
  assert(!missing_export);
  assert(!loaded);
  assert(errors.str().find("failed loading 'libsass_support'") != std::string::npos);
  assert(errors.str().find("failed loading plugin") != std::string::npos);
#ifdef _WIN32
  assert(invalid_path == 0);
  assert(errors.str().find("plugin path contains invalid utf8") != std::string::npos);
#endif
#ifdef _WIN32
  FreeLibrary(handle);
#else
  dlclose(handle);
#endif
  });
  return TEST_END();
}
