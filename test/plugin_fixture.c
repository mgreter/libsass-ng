#include <stdint.h>
#include <string.h>

#ifdef _WIN32
#define TEST_EXPORT __declspec(dllexport)
#else
#define TEST_EXPORT __attribute__((visibility("default")))
#endif

static char version[256];
static int null_version;
static int initialized;
static uint32_t seed;

TEST_EXPORT void fixture_set_version(const char* value)
{
  null_version = value == 0;
  if (null_version) return;
  size_t length = strlen(value);
  if (length >= sizeof(version)) length = sizeof(version) - 1;
  memcpy(version, value, length);
  version[length] = '\0';
}

#ifndef TEST_PLUGIN_NO_VERSION
TEST_EXPORT const char* libsass_get_version(void)
{
  return null_version ? 0 : version;
}
#endif

TEST_EXPORT const char* libsass_set_seed_function(uint32_t value)
{
  seed = value;
  return "seed-set";
}

struct SassCompiler;
TEST_EXPORT void libsass_init_plugin(struct SassCompiler* compiler)
{
  if (compiler != 0) ++initialized;
}

TEST_EXPORT int fixture_get_initializations(void)
{
  return initialized;
}

TEST_EXPORT uint32_t fixture_get_seed(void)
{
  return seed;
}
