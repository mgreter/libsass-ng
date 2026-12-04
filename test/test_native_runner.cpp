/* SPDX-License-Identifier: MIT */
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

static std::string executable;
static void make_directory(const char* path)
{
#ifdef _WIN32
  _mkdir(path);
#else
  mkdir(path, 0777);
#endif
}
static void copy_binary(const std::string& source, const std::string& path)
{
  std::ifstream in(source.c_str(), std::ios::binary);
  std::ofstream out(path.c_str(), std::ios::binary | std::ios::trunc);
  assert(in.is_open() && out.is_open());
  out << in.rdbuf(); out.close();
  assert(!in.bad() && !out.fail());
#ifndef _WIN32
  assert(chmod(path.c_str(), 0755) == 0);
#endif
}
static int invoke(const std::string& args, std::string& output)
{
#ifdef _WIN32
  const std::string runner = "../../test-native.exe";
#else
  const std::string runner = "../../test-native";
#endif
  std::string command = "\"" + runner + "\" " + args + " > native-runner-test.log 2>&1";
#ifdef _WIN32
  command = "\"" + command + "\"";
#endif
  int status = std::system(command.c_str());
  std::ifstream input("native-runner-test.log", std::ios::binary);
  assert(input.is_open());
  std::ostringstream text; text << input.rdbuf();
  assert(!input.bad());
  output = text.str();
  input.close();
  assert(std::remove("native-runner-test.log") == 0);
  return status;
}

static void cli_and_outcomes()
{
  char cwd[32768];
#ifdef _WIN32
  assert(_getcwd(cwd, sizeof(cwd)) != NULL);
  const std::string ext = ".exe";
#else
  assert(getcwd(cwd, sizeof(cwd)) != NULL);
  const std::string ext;
#endif
  const std::string build = std::string(cwd) + "/fake-build";
  make_directory(build.c_str());
  copy_binary(executable, build + "/pass" + ext);
  copy_binary(executable, build + "/skip" + ext);
  copy_binary(executable, build + "/fail" + ext);
  copy_binary(executable, build + "/test_api_995" + ext);
  copy_binary(executable, build + "/test_plugin_loading" + ext);
  copy_binary("../../test-native" + ext, build + "/test-native" + ext);
  {
    std::ofstream manifest((build + "/test-native.manifest").c_str());
    manifest << build << "\n" << cwd << "/module-comment-fixtures\nyes\n"
             << (ext.empty() ? "none" : ext) << "\n-\n-\nso\npass skip\n";
    assert(manifest.good());
  }
  std::string out;
  assert(invoke("--help", out) == 0 && out.find("--filter") != std::string::npos);
  assert(invoke("--jobs=0", out) != 0 && out.find("1 to 256") != std::string::npos);
  const std::string common = "\"" + build + "\" \"" + cwd + "/module-comment-fixtures\" yes " + (ext.empty() ? "none" : ext) + " - - so ";
  {
    std::string command = "\"" + build + "/test-native" + ext + "\" --filter=pass > standalone.log 2>&1";
#ifdef _WIN32
    command = "\"" + command + "\"";
#endif
    assert(std::system(command.c_str()) == 0);
    std::ifstream input("standalone.log");
    std::ostringstream text; text << input.rdbuf();
    assert(text.str().find("suites=1 pass=1 fail=0 skip=0") != std::string::npos);
    input.close(); assert(std::remove("standalone.log") == 0);
  }
  assert(invoke("--jobs=2 " + common + "pass skip", out) == 0);
  assert(out.find("suites=2 pass=1 fail=0 skip=1") != std::string::npos);
  assert(out.find("[SUITE SKIP] skip") != std::string::npos);
  assert(out.find("fake pass detail") == std::string::npos);
  const std::string relative = "fake-build module-comment-fixtures yes " + (ext.empty() ? "none" : ext) + " - - so ";
  assert(invoke("--verbose " + relative + "pass test_api_995 test_plugin_loading", out) == 0);
  assert(out.find("suites=3 pass=3 fail=0 skip=0") != std::string::npos);
  assert(out.find("api pwd") != std::string::npos && out.find("plugin arguments verified") != std::string::npos);
  assert(invoke("--verbose --filter=pass " + common + "pass skip", out) == 0);
  assert(out.find("suites=1 pass=1 fail=0 skip=0") != std::string::npos);
  assert(out.find("fake pass detail") != std::string::npos);
  assert(invoke("--filter=PASS " + common + "pass skip", out) != 0);
  assert(out.find("no suites matched") != std::string::npos);
  assert(invoke("-j2 " + common + "pass fail", out) != 0);
  assert(out.find("suites=2 pass=1 fail=1 skip=0") != std::string::npos);
  assert(out.find("fake failure detail") != std::string::npos);
  assert(invoke(common + "missing", out) != 0);
  assert(out.find("suites=1 pass=0 fail=1 skip=0") != std::string::npos);
  assert(invoke("--verbose " + common + "test_api_995 test_plugin_loading", out) == 0);
  assert(out.find("api initial") != std::string::npos && out.find("api pwd") != std::string::npos);
  assert(out.find("plugin arguments verified") != std::string::npos);
  assert(invoke("--verbose " + common + "test_json_library", out) != 0);
  std::string nowrap = "\"" + build + "\" \"" + cwd + "/module-comment-fixtures\" no " + (ext.empty() ? "none" : ext) + " - - so ";
  assert(invoke(nowrap + "test_json_library", out) == 0);
  assert(out.find("TEST_WRAP=no") != std::string::npos);
  assert(std::remove((build + "/test-native.manifest").c_str()) == 0);
  assert(std::remove((build + "/test-native" + ext).c_str()) == 0);
  assert(std::remove((build + "/pass" + ext).c_str()) == 0);
  assert(std::remove((build + "/skip" + ext).c_str()) == 0);
  assert(std::remove((build + "/fail" + ext).c_str()) == 0);
  assert(std::remove((build + "/test_api_995" + ext).c_str()) == 0);
  assert(std::remove((build + "/test_plugin_loading" + ext).c_str()) == 0);
}

int main(int argc, char** argv)
{
  executable = argv[0];
  size_t slash = executable.find_last_of("/\\");
  std::string name = executable.substr(slash == std::string::npos ? 0 : slash + 1);
  if (name == "test_api_995" || name == "test_api_995.exe") {
    if (argc == 1) std::printf("api initial\n");
    else if (argc == 2 && std::string(argv[1]) == "--pwd-only") std::printf("api pwd\n");
    else return 1;
    return 0;
  }
  if (name == "test_plugin_loading" || name == "test_plugin_loading.exe") {
    if (argc != 3 || std::string(argv[1]).find("/plugin-fixtures/fixture.so") == std::string::npos ||
        std::string(argv[2]).find("/plugin-fixtures/no-version.so") == std::string::npos) return 1;
    std::printf("plugin arguments verified\n"); return 0;
  }
  if (name == "skip" || name == "skip.exe") { std::printf("skip without newline"); return 77; }
  if (name == "fail" || name == "fail.exe") { std::fprintf(stderr, "fake failure detail\n"); return 1; }
  if (name == "pass" || name == "pass.exe") {
    std::ifstream fixture("module-comment-fixtures/_upstream.scss");
    if (!fixture) return 1;
    std::printf("fake pass detail\n"); return 0;
  }
  (void)argc;
  TEST_BEGIN();
  TEST_RUN(cli_and_outcomes());
  return TEST_END();
}
