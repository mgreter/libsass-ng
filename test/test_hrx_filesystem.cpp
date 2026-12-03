#include <sass.h>
#include "../utils/hrx_filesystem.hpp"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#ifdef _WIN32
#include <process.h>
#define TEST_PID _getpid
#define TEST_RMDIR _rmdir
#else
#include <unistd.h>
#define TEST_PID getpid
#define TEST_RMDIR rmdir
#endif

static void extraction_owns_new_destination()
{
  std::ostringstream name;
  name << "hrx-test-owned-" << TEST_PID();
  const std::string root = name.str();
  const std::string output = root + "/output";
  assert(hrx_fs::create_dir(root) == 0);
  struct SassHrx* archive = NULL;
  assert(sass_hrx_parse_copy(NULL, 0, &archive, NULL) == SASS_HRX_OK);
  assert(sass_hrx_add_copy(archive, "nested/data", false, "x\0y", 3) == SASS_HRX_OK);
  assert(sass_hrx_add_copy(archive, "empty", true, NULL, 0) == SASS_HRX_OK);
  std::string error;
  assert(hrx_fs::unpack(archive, output, error));
  std::ifstream input((output + "/nested/data").c_str(), std::ios::binary);
  std::string bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
  assert(bytes.size() == 3 && bytes[0] == 'x' && bytes[1] == '\0' && bytes[2] == 'y');
  input.close();
  assert(!hrx_fs::unpack(archive, output, error));
  assert(!error.empty());
  sass_hrx_delete(archive);
  assert(std::remove((output + "/nested/data").c_str()) == 0);
  assert(TEST_RMDIR((output + "/nested").c_str()) == 0);
  assert(TEST_RMDIR((output + "/empty").c_str()) == 0);
  assert(TEST_RMDIR(output.c_str()) == 0);
  assert(TEST_RMDIR(root.c_str()) == 0);
}

static void extraction_rejects_host_aliases()
{
#ifdef _WIN32
  assert(!hrx_fs::safe_component("NUL.txt"));
  assert(!hrx_fs::safe_component("file."));
  assert(!hrx_fs::safe_component("a?b"));
  std::ostringstream name;
  name << "hrx-alias-owned-" << TEST_PID();
  struct SassHrx* archive = NULL;
  assert(sass_hrx_parse_copy(NULL, 0, &archive, NULL) == SASS_HRX_OK);
  assert(sass_hrx_add_copy(archive, "a/x", false, "x", 1) == SASS_HRX_OK);
  assert(sass_hrx_add_copy(archive, "A/y", false, "y", 1) == SASS_HRX_OK);
  std::string error;
  std::vector<hrx_fs::CreatedPath> created;
  assert(!hrx_fs::unpack(archive, name.str(), error, &created));
  assert(error.find("aliased path") != std::string::npos);
  assert(hrx_fs::cleanup(created));
  sass_hrx_delete(archive);
#else
  assert(hrx_fs::safe_component("NUL.txt"));
#endif
}

int main()
{
  TEST_BEGIN();
  TEST_RUN(extraction_owns_new_destination());
  TEST_RUN(extraction_rejects_host_aliases());
  return TEST_END();
}
