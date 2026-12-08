/* SPDX-License-Identifier: MIT */
#define NATIVE_RUNNER_TESTING 1
#define main native_runner_entry
#include "native_runner.cpp"
#undef main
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
  assert(std::remove(path.c_str()) == 0 || errno == ENOENT);
#ifdef _WIN32
  if (CreateHardLinkW(wide(path).c_str(), wide(source).c_str(), NULL)) return;
#else
  if (link(source.c_str(), path.c_str()) == 0) return;
#endif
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

static void timeout_execution();

static void cli_and_outcomes()
{
  std::thread timeout_checks(timeout_execution);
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
  copy_binary(executable, build + "/slow" + ext);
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
  assert(out.find("--timeout") != std::string::npos);
  assert(invoke("--jobs=0", out) != 0 && out.find("1 to 256") != std::string::npos);
  const char* invalid_timeout[] = { "-1", "+1", "1.5", "abc", "999999999999999999999" };
  for (size_t i = 0; i < sizeof(invalid_timeout) / sizeof(invalid_timeout[0]); ++i)
    assert(invoke(std::string("--timeout=") + invalid_timeout[i], out) != 0 && out.find("--timeout must") != std::string::npos);
  assert(invoke("--timeout", out) != 0 && out.find("requires an argument") != std::string::npos);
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
  std::string command = "\"" + absolute_path(executable) + "\" --runner-test --jobs=1 --timeout=1 " + common + "slow pass > timeout-runner.log 2>&1";
#ifdef _WIN32
  command = "\"" + command + "\"";
#endif
  assert(std::system(command.c_str()) != 0);
  assert(read_file("timeout-runner.log", out));
  assert(out.find("suite slow timed out after 1 seconds") != std::string::npos);
  assert(out.find("child started") != std::string::npos);
  assert(out.find("descendant started") != std::string::npos);
  assert(out.find("descendant finished") == std::string::npos);
  assert(out.find("suites=2 pass=1 fail=1 skip=0") != std::string::npos);
  std::string suite_log;
  assert(read_file(build + "/runner-logs/slow.log", suite_log));
  assert(suite_log.find("child started") != std::string::npos);
  assert(suite_log.find("timed out after 1 seconds") != std::string::npos);
  std::string child_log;
  assert(read_file("fake-build/run/slow/output.log", child_log));
  assert(child_log.find("descendant started") != std::string::npos);
  assert(child_log.find("descendant finished") == std::string::npos);
  // A surviving descendant would finish during this interval and append to the log.
  std::this_thread::sleep_for(std::chrono::seconds(16));
  assert(read_file("fake-build/run/slow/output.log", child_log));
  assert(child_log.find("descendant finished") == std::string::npos);
  assert(std::remove("timeout-runner.log") == 0);
  timeout_checks.join();
  assert(std::remove((build + "/test-native.manifest").c_str()) == 0);
  assert(std::remove((build + "/test-native" + ext).c_str()) == 0);
  assert(std::remove((build + "/pass" + ext).c_str()) == 0);
  assert(std::remove((build + "/skip" + ext).c_str()) == 0);
  assert(std::remove((build + "/fail" + ext).c_str()) == 0);
  assert(std::remove((build + "/slow" + ext).c_str()) == 0);
  assert(std::remove((build + "/test_api_995" + ext).c_str()) == 0);
  assert(std::remove((build + "/test_plugin_loading" + ext).c_str()) == 0);
}

static void timeout_execution()
{
  const std::string cwd = absolute_path("."), exe = absolute_path(executable);
  assert(!cwd.empty() && !exe.empty());
  const char* logs[] = { "timeout-expired.log", "timeout-disabled.log", "timeout-raised.log" };
  int status[] = { -1, -1, -1 };
  std::string diagnostics[3];
  std::vector<std::thread> threads;
  for (size_t i = 0; i < 3; ++i) {
    threads.push_back(std::thread([&, i]() {
      Deadline deadline(i == 1 ? 0 : (i == 0 ? 10 : 40));
      // A disabled deadline must remain disabled even when its end is in the past.
      if (i == 1) deadline.end = Clock::now() - std::chrono::seconds(1);
      std::vector<std::string> args(1, i == 0 ? "--timeout-hung-child" : "--timeout-child");
      status[i] = execute(exe, args, cwd, cwd + "/" + logs[i], deadline, diagnostics[i]);
    }));
  }
  for (size_t i = 0; i < threads.size(); ++i) threads[i].join();
  for (size_t i = 0; i < 3; ++i) {
    std::string output;
    assert(read_file(logs[i], output));
    assert(diagnostics[i].empty());
    assert(output.find("child started") != std::string::npos);
    if (i == 0) {
      assert(status[i] == timeout_status);
      assert(output.find("child finished") == std::string::npos);
    } else {
      assert(status[i] == 0);
      assert(output.find("child finished") != std::string::npos);
    }
    assert(std::remove(logs[i]) == 0);
  }
}

int main(int argc, char** argv)
{
  if (argc > 1 && std::string(argv[1]) == "--runner-test") {
    // Leave time for the child and its descendant to start on busy CI hosts.
    test_deadline_milliseconds = 10000;
    return native_runner_entry(argc - 1, argv + 1);
  }
  const std::string invoked = argv[0];
  const size_t name_start = invoked.find_last_of("/\\");
  const std::string invoked_name = invoked.substr(name_start == std::string::npos ? 0 : name_start + 1);
  if (argc == 1 && (invoked_name == "slow" || invoked_name == "slow.exe")) {
    std::puts("child started");
    std::fflush(stdout);
    std::string command = "\"" + invoked + "\" --timeout-descendant";
#ifdef _WIN32
    command = "\"" + command + "\"";
#endif
    return std::system(command.c_str());
  }
  if (argc == 2 && (std::string(argv[1]) == "--timeout-child" ||
                    std::string(argv[1]) == "--timeout-hung-child" ||
                    std::string(argv[1]) == "--timeout-descendant")) {
    const bool descendant = std::string(argv[1]) == "--timeout-descendant";
    const bool hung = std::string(argv[1]) == "--timeout-hung-child";
    std::puts(descendant ? "descendant started" : "child started");
    std::fflush(stdout);
    std::this_thread::sleep_for(std::chrono::seconds(descendant ? 15 : (hung ? 60 : 12)));
    std::puts(descendant ? "descendant finished" : "child finished");
    return 0;
  }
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
