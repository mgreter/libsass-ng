/* SPDX-License-Identifier: MIT */
#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#include <windows.h>
#include <io.h>
#else
#include <unistd.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <sys/resource.h>
#include <signal.h>
#include <limits.h>
#include <dirent.h>
#endif
#include <sass.h>
#include "terminal.hpp"
#include "../utils/progress.hpp"
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <stdexcept>
#include <iomanip>
#include <iostream>
#include <limits>
#include <mutex>
#include <sstream>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace {
using namespace SassProgress;
struct Options {
  std::string jobs, filter, timeout;
  bool verbose, help;
  std::vector<std::string> arguments;
  Options() : jobs("1"), timeout("30"), verbose(false), help(false) {}
};
Options* options;
void set_jobs(SassGetOpt*, SassOptionValue v) { options->jobs = v.string ? v.string : ""; }
void set_filter(SassGetOpt*, SassOptionValue v) { options->filter = v.string ? v.string : ""; }
void set_timeout(SassGetOpt*, SassOptionValue v) { options->timeout = v.string ? v.string : ""; }
void set_verbose(SassGetOpt*, SassOptionValue v) { options->verbose = v.boolean; }
void set_help(SassGetOpt*, SassOptionValue v) { options->help = v.boolean; }
void add_argument(SassGetOpt*, const char* value) { options->arguments.push_back(value); }

#ifdef _WIN32
std::wstring wide(const std::string& text) {
  if (text.empty()) return std::wstring();
  int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1, NULL, 0);
  if (!n) return std::wstring();
  std::vector<wchar_t> result(static_cast<size_t>(n));
  if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1, &result[0], n)) return std::wstring();
  return std::wstring(&result[0]);
}
std::string utf8(const std::wstring& text) {
  int n = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, NULL, 0, NULL, NULL);
  if (!n) return std::string();
  std::vector<char> result(static_cast<size_t>(n));
  if (!WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, &result[0], n, NULL, NULL)) return std::string();
  return std::string(&result[0]);
}
std::wstring quote(const std::wstring& text) {
  std::wstring out = L"\""; size_t slashes = 0;
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == L'\\') { ++slashes; continue; }
    if (text[i] == L'\"') { out.append(slashes * 2 + 1, L'\\'); out += L'\"'; }
    else { out.append(slashes, L'\\'); out += text[i]; }
    slashes = 0;
  }
  out.append(slashes * 2, L'\\'); return out + L'\"';
}
#endif

std::string executable_directory(const char* argv0) {
#ifdef _WIN32
  (void)argv0;
  std::vector<wchar_t> path(32768);
  DWORD n = GetModuleFileNameW(NULL, &path[0], static_cast<DWORD>(path.size()));
  if (!n || n >= path.size()) return std::string();
  std::wstring name(&path[0], n);
  size_t slash = name.find_last_of(L"\\/");
  return slash == std::wstring::npos ? std::string() : utf8(name.substr(0, slash));
#else
  std::string name(argv0);
  if (name.find('/') == std::string::npos) {
    const char* env = std::getenv("PATH");
    if (!env) return std::string();
    const std::string paths(env);
    bool found = false;
    for (size_t start = 0;;) {
      size_t end = paths.find(':', start);
      std::string path = paths.substr(start, end == std::string::npos ? end : end - start);
      std::string candidate = (path.empty() ? "." : path) + "/" + name;
      if (access(candidate.c_str(), X_OK) == 0) { name = candidate; found = true; break; }
      if (end == std::string::npos) break;
      start = end + 1;
    }
    if (!found) return std::string();
  }
  char resolved[PATH_MAX];
  if (!realpath(name.c_str(), resolved)) return std::string();
  name = resolved;
  size_t slash = name.find_last_of('/');
  return slash == std::string::npos ? std::string() : name.substr(0, slash ? slash : 1);
#endif
}

bool load_manifest(const char* argv0, std::vector<std::string>& arguments) {
  std::string dir = executable_directory(argv0);
  if (dir.empty()) return false;
  std::ifstream input((dir + "/test-native.manifest").c_str());
  std::string line;
  for (size_t i = 0; i < 7; ++i) {
    if (!std::getline(input, line)) return false;
    if (!line.empty() && line[line.size() - 1] == '\r') line.resize(line.size() - 1);
    if (line.empty()) return false;
    arguments.push_back(i == 0 ? dir : line);
  }
  if (!std::getline(input, line)) return false;
  std::istringstream suites(line);
  while (suites >> line) arguments.push_back(line);
  return arguments.size() > 7;
}

std::string absolute_path(const std::string& path) {
#ifdef _WIN32
  std::wstring name = wide(path);
  if (name.empty()) return std::string();
  DWORD size = GetFullPathNameW(name.c_str(), 0, NULL, NULL);
  if (!size) return std::string();
  std::vector<wchar_t> result(size);
  DWORD length = GetFullPathNameW(name.c_str(), size, &result[0], NULL);
  return length && length < size ? utf8(std::wstring(&result[0], length)) : std::string();
#else
  char resolved[PATH_MAX];
  return realpath(path.c_str(), resolved) ? std::string(resolved) : std::string();
#endif
}

bool directory(const std::string& path) {
#ifdef _WIN32
  std::wstring name = wide(path);
  if (CreateDirectoryW(name.c_str(), NULL)) return true;
  DWORD attrs = GetFileAttributesW(name.c_str());
  return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY);
#else
  if (mkdir(path.c_str(), 0777) == 0) return true;
  struct stat st;
  return errno == EEXIST && stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

bool copy_file(const std::string& from, const std::string& to) {
#ifdef _WIN32
  return CopyFileW(wide(from).c_str(), wide(to).c_str(), FALSE) != 0;
#else
  std::ifstream input(from.c_str(), std::ios::binary);
  std::ofstream output(to.c_str(), std::ios::binary | std::ios::trunc);
  if (!input || !output) return false;
  char buffer[8192];
  while (input.read(buffer, sizeof(buffer)) || input.gcount()) output.write(buffer, input.gcount());
  output.close();
  return !input.bad() && !output.fail();
#endif
}

bool copy_tree(const std::string& from, const std::string& to) {
  if (!directory(to)) return false;
#ifdef _WIN32
  WIN32_FIND_DATAW data;
  HANDLE find = FindFirstFileW((wide(from) + L"/*").c_str(), &data);
  if (find == INVALID_HANDLE_VALUE) return false;
  bool ok = true;
  do {
    if (!wcscmp(data.cFileName, L".") || !wcscmp(data.cFileName, L"..")) continue;
    int n = WideCharToMultiByte(CP_UTF8, 0, data.cFileName, -1, NULL, 0, NULL, NULL);
    if (!n) { ok = false; break; }
    std::vector<char> name(static_cast<size_t>(n));
    if (!WideCharToMultiByte(CP_UTF8, 0, data.cFileName, -1, &name[0], n, NULL, NULL)) { ok = false; break; }
    std::string src = from + "/" + &name[0], dst = to + "/" + &name[0];
    if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ? copy_tree(src, dst) : copy_file(src, dst))) { ok = false; break; }
  } while (FindNextFileW(find, &data));
  if (ok && GetLastError() != ERROR_NO_MORE_FILES) ok = false;
  FindClose(find); return ok;
#else
  DIR* dir = opendir(from.c_str());
  if (!dir) return false;
  bool ok = true;
  for (;;) {
    errno = 0;
    struct dirent* entry = readdir(dir);
    if (!entry) { if (errno) ok = false; break; }
    std::string name = entry->d_name;
    if (name == "." || name == "..") continue;
    std::string src = from + "/" + name, dst = to + "/" + name;
    struct stat st;
    if (stat(src.c_str(), &st) != 0 || !(S_ISDIR(st.st_mode) ? copy_tree(src, dst) : copy_file(src, dst))) { ok = false; break; }
  }
  if (closedir(dir) != 0) ok = false;
  return ok;
#endif
}

const int timeout_status = -2;
#ifdef NATIVE_RUNNER_TESTING
unsigned int test_deadline_milliseconds = 1000;
#endif
struct Deadline {
  int seconds;
  Clock::time_point end;
  explicit Deadline(int limit) : seconds(limit), end(Clock::now() +
#ifdef NATIVE_RUNNER_TESTING
    std::chrono::milliseconds(static_cast<int64_t>(limit) * test_deadline_milliseconds)
#else
    std::chrono::seconds(limit)
#endif
  ) {}
  bool expired() const { return seconds != 0 && Clock::now() >= end; }
};

int execute(const std::string& exe, const std::vector<std::string>& args,
            const std::string& cwd, const std::string& log, const Deadline& deadline,
            std::string& diagnostics, bool append = false, bool no_core = false) {
#ifdef _WIN32
  (void)no_core;
  std::wstring path = wide(log), executable = wide(exe), workdir = wide(cwd);
  if (path.empty() || executable.empty() || workdir.empty()) return -1;
  SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
  HANDLE output = CreateFileW(path.c_str(), append ? FILE_APPEND_DATA : GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
    append ? OPEN_ALWAYS : CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  if (output == INVALID_HANDLE_VALUE) return -1;
  if (deadline.expired()) { CloseHandle(output); return timeout_status; }
  std::wstring command = quote(executable);
  for (size_t i = 0; i < args.size(); ++i) command += L" " + quote(wide(args[i]));
  std::vector<wchar_t> cmd(command.begin(), command.end()); cmd.push_back(0);
  const auto error = [&](const char* operation, DWORD code) {
    diagnostics += "native runner: " + std::string(operation) + " failed for " + exe +
      " (Windows error " + std::to_string(code) + ")\n";
  };
  HANDLE input = NULL;
  HANDLE original_input = GetStdHandle(STD_INPUT_HANDLE);
  if (!original_input || original_input == INVALID_HANDLE_VALUE) {
    input = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
  } else if (!DuplicateHandle(GetCurrentProcess(), original_input, GetCurrentProcess(), &input, 0, TRUE, DUPLICATE_SAME_ACCESS)) {
    error("DuplicateHandle(stdin)", GetLastError()); CloseHandle(output); return -1;
  }
  if (input == INVALID_HANDLE_VALUE) { error("CreateFile(stdin)", GetLastError()); CloseHandle(output); return -1; }
  // Every spawn uses a whitelist: another worker's inheritable log handle cannot leak.
  STARTUPINFOEXW si = {}; si.StartupInfo.cb = sizeof(si); si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  si.StartupInfo.hStdOutput = output; si.StartupInfo.hStdError = output; si.StartupInfo.hStdInput = input;
  SIZE_T bytes = 0;
  InitializeProcThreadAttributeList(NULL, 1, 0, &bytes);
  if (!bytes) { error("InitializeProcThreadAttributeList(size)", GetLastError()); CloseHandle(input); CloseHandle(output); return -1; }
  std::vector<unsigned char> attributes(bytes);
  si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(&attributes[0]);
  if (!InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &bytes)) {
    error("InitializeProcThreadAttributeList", GetLastError()); CloseHandle(input); CloseHandle(output); return -1;
  }
  HANDLE inherited[] = {output, input};
  if (!UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherited, sizeof(inherited), NULL, NULL)) {
    error("UpdateProcThreadAttribute", GetLastError()); DeleteProcThreadAttributeList(si.lpAttributeList);
    CloseHandle(input); CloseHandle(output); return -1;
  }
  HANDLE job = CreateJobObjectW(NULL, NULL);
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {};
  limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
  if (!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits))) {
    error("CreateJobObject/SetInformationJobObject", GetLastError());
    if (job) CloseHandle(job);
    DeleteProcThreadAttributeList(si.lpAttributeList); CloseHandle(input); CloseHandle(output); return -1;
  }
  // Assign before resuming so even immediately spawned descendants belong to the job.
  PROCESS_INFORMATION pi = {};
  BOOL ok = CreateProcessW(executable.c_str(), &cmd[0], NULL, NULL, TRUE,
    CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT, NULL, workdir.c_str(), &si.StartupInfo, &pi);
  DWORD spawn_error = ok ? ERROR_SUCCESS : GetLastError();
  DeleteProcThreadAttributeList(si.lpAttributeList); CloseHandle(input); CloseHandle(output);
  if (!ok) { error("CreateProcess", spawn_error); CloseHandle(job); return -1; }
  bool assigned = AssignProcessToJobObject(job, pi.hProcess) != 0;
  bool resumed = false;
  if (!assigned) error("AssignProcessToJobObject", GetLastError());
  else {
    resumed = ResumeThread(pi.hThread) != static_cast<DWORD>(-1);
    if (!resumed) error("ResumeThread", GetLastError());
  }
  CloseHandle(pi.hThread);
  int status = -1;
  if (resumed) for (;;) {
    DWORD waited = WaitForSingleObject(pi.hProcess, deadline.seconds ? 10 : INFINITE);
    if (waited == WAIT_OBJECT_0) {
      DWORD code;
      if (GetExitCodeProcess(pi.hProcess, &code)) status = static_cast<int>(code);
      else error("GetExitCodeProcess", GetLastError());
      break;
    }
    if (waited != WAIT_TIMEOUT) { error("WaitForSingleObject", GetLastError()); break; }
    if (deadline.expired()) { status = timeout_status; break; }
  }
  bool cleanup_ok = true;
  if (!TerminateJobObject(job, 1)) { error("TerminateJobObject", GetLastError()); cleanup_ok = false; }
  if (!assigned || !cleanup_ok) {
    if (!TerminateProcess(pi.hProcess, 1)) {
      DWORD termination_error = GetLastError();
      if (WaitForSingleObject(pi.hProcess, 0) != WAIT_OBJECT_0) {
        error("TerminateProcess", termination_error); cleanup_ok = false;
      }
    }
    // Closing a kill-on-close job is an additional cancellation attempt.
    CloseHandle(job); job = NULL;
  }
  const Clock::time_point cleanup_end = Clock::now() + std::chrono::seconds(5);
  for (;;) {
    DWORD waited = WaitForSingleObject(pi.hProcess, 0);
    if (waited == WAIT_FAILED) { error("cleanup wait", GetLastError()); cleanup_ok = false; break; }
    bool active = waited != WAIT_OBJECT_0;
    if (job) {
      JOBOBJECT_BASIC_ACCOUNTING_INFORMATION accounting = {};
      if (!QueryInformationJobObject(job, JobObjectBasicAccountingInformation, &accounting, sizeof(accounting), NULL)) {
        error("QueryInformationJobObject", GetLastError()); cleanup_ok = false; break;
      }
      active = active || accounting.ActiveProcesses != 0;
    }
    if (!active) break;
    if (Clock::now() >= cleanup_end) {
      diagnostics += "native runner: process cleanup exceeded 5 seconds for " + exe + "\n";
      cleanup_ok = false; break;
    }
    Sleep(1);
  }
  CloseHandle(pi.hProcess); if (job) CloseHandle(job);
  if (!cleanup_ok && status != timeout_status) status = -1;
  return status;
#else
  int fd = open(log.c_str(), O_WRONLY | O_CREAT | (append ? O_APPEND : O_TRUNC), 0666);
  if (fd < 0) return -1;
  if (deadline.expired()) { close(fd); return timeout_status; }
  std::vector<char*> argv;
  argv.push_back(const_cast<char*>(exe.c_str()));
  for (size_t i = 0; i < args.size(); ++i) argv.push_back(const_cast<char*>(args[i].c_str()));
  argv.push_back(NULL);
  pid_t pid = fork();
  if (pid == 0) {
    if (setpgid(0, 0) != 0) _exit(127);
    if (no_core) { struct rlimit limit = {0, 0}; setrlimit(RLIMIT_CORE, &limit); }
    if (chdir(cwd.c_str()) || dup2(fd, STDOUT_FILENO) < 0 || dup2(fd, STDERR_FILENO) < 0) _exit(127);
    close(fd); execv(exe.c_str(), &argv[0]); _exit(127);
  }
  close(fd);
  if (pid < 0) return -1;
  // Both sides establish the group, closing the fork/exec race before cancellation.
  while (setpgid(pid, pid) < 0 && errno == EINTR) {}
  int status;
  for (;;) {
    pid_t waited = waitpid(pid, &status, deadline.seconds ? WNOHANG : 0);
    if (waited == pid) break;
    if (waited < 0) { if (errno == EINTR) continue; return -1; }
    if (deadline.expired()) {
      // Do not reap first: the owned PID cannot be reused while it is still our child.
      if (kill(-pid, SIGKILL) < 0 && errno != ESRCH)
        diagnostics += "native runner: kill(process group) failed for " + exe + " (errno " + std::to_string(errno) + ")\n";
      if (kill(pid, SIGKILL) < 0 && errno != ESRCH)
        diagnostics += "native runner: kill(child) failed for " + exe + " (errno " + std::to_string(errno) + ")\n";
      const Clock::time_point cleanup_end = Clock::now() + std::chrono::seconds(5);
      for (;;) {
        waited = waitpid(pid, &status, WNOHANG);
        if (waited == pid) break;
        if (waited < 0 && errno != EINTR) {
          diagnostics += "native runner: cleanup waitpid failed for " + exe + " (errno " + std::to_string(errno) + ")\n";
          break;
        }
        if (Clock::now() >= cleanup_end) {
          diagnostics += "native runner: process cleanup exceeded 5 seconds for " + exe + "\n";
          break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
      }
      return timeout_status;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return WIFEXITED(status) ? WEXITSTATUS(status) : WIFSIGNALED(status) ? 128 + WTERMSIG(status) : -1;
#endif
}

bool read_file(const std::string& path, std::string& content) {
  std::ifstream input(path.c_str(), std::ios::binary);
  if (!input) return false;
  std::ostringstream data; data << input.rdbuf(); content = data.str();
  return !input.bad();
}

int harness(const std::string& build, const std::string& ext, const std::string& cwd,
            std::string& output, const Deadline& deadline) {
  output = "[SUITE RUN] test_harness\n";
  const char* names[] = {"pass", "cpp-pass", "cpp-fail", "fail", "empty", "no-assertions"};
  const char* modes[] = {"", "", "fail", "fail", "empty", "no-assertions"};
  for (size_t i = 0; i < 6; ++i) {
    if (deadline.expired()) return timeout_status;
    std::string log = build + "/harness-" + names[i] + ".log", data, diagnostics;
    std::vector<std::string> args;
    if (*modes[i]) args.push_back(modes[i]);
    int status = execute(build + (i == 1 || i == 2 ? "/test_harness_cpp" : "/test_harness") + ext, args, cwd, log, deadline, diagnostics, false, i >= 2);
    output += diagnostics;
    if (status == timeout_status) {
      if (read_file(log, data)) output += data;
      return timeout_status;
    }
    if (!read_file(log, data)) { output += "native runner: cannot read " + log + "\n"; return 1; }
    if (i < 2) output += data;
    const char* required = i == 1 ? "3 cases, 5 assertions" : i == 2 ? ":: failure diagnostics name their case" : i >= 3 ? "[FAIL]" : "";
    bool ok = (i < 2 ? status == 0 : status != 0 && status != 77 && status != -1) && data.find(required) != std::string::npos;
    if (i >= 2) ok = ok && data.find("assertion failed:") != std::string::npos;
    if (i == 3) ok = ok && data.find("intentional failure") != std::string::npos && data.find("harness failure control") != std::string::npos && data.find("harness_selftest.c:") != std::string::npos;
    if (!ok) { output += "native runner: harness diagnostic or exit status mismatch in " + log + "\n" + data; return 1; }
  }
  output += "[PASS] harness rejects failing named cases and empty execution under NDEBUG\n[SUITE PASS] test_harness\n";
  return 0;
}

#ifdef _WIN32
bool runtime_path(const std::string& compiler, const std::string& configured) {
  if (compiler == "-" && configured == "-") return true;
  std::wstring dir = configured == "-" ? std::wstring() : wide(configured);
  if (dir.empty()) {
    wchar_t found[32768];
    DWORD n = SearchPathW(NULL, wide(compiler).c_str(), L".exe", 32768, found, NULL);
    if (!n || n >= 32768) return false;
    dir.assign(found); size_t slash = dir.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return false;
    dir.resize(slash);
  }
  DWORD n = GetEnvironmentVariableW(L"PATH", NULL, 0);
  std::vector<wchar_t> old(n ? n : 1, 0);
  if (n && !GetEnvironmentVariableW(L"PATH", &old[0], n)) return false;
  return SetEnvironmentVariableW(L"PATH", (dir + L";" + &old[0]).c_str()) != 0;
}
#endif
struct Result { int status; std::string skip, output; Result() : status(-1) {} };

std::string skip_line(const std::string& output, const std::string& suite) {
  const std::string prefix = "[SUITE SKIP] " + suite;
  std::istringstream lines(output);
  std::string line;
  while (std::getline(lines, line)) {
    if (!line.empty() && line[line.size() - 1] == '\r') line.resize(line.size() - 1);
    if (line.compare(0, prefix.size(), prefix) == 0 &&
        (line.size() == prefix.size() || line[prefix.size()] == ':')) return line;
  }
  return "";
}
}

int main(int argc, char** argv) {
  Clock::time_point started = Clock::now();
  Options cli; options = &cli;
  SassCompiler* compiler = sass_make_compiler();
  if (!compiler) { std::cerr << "cannot create option parser\n"; return 2; }
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_logger_colors(compiler, false);
  sass_compiler_set_logger_unicode(compiler, false);
  SassGetOpt* parser = sass_make_getopt(compiler);
  if (!parser) { sass_delete_compiler(compiler); std::cerr << "cannot create option parser\n"; return 2; }
  sass_getopt_register_option(parser, 'h', "help", "Show this help.", true, NULL, false, NULL, NULL, set_help);
  sass_getopt_register_option(parser, 'v', "verbose", "Print output for every suite.", true, NULL, false, NULL, NULL, set_verbose);
  sass_getopt_register_option(parser, 'j', "jobs", "Maximum parallel suites (1-256).", false, "N", false, NULL, NULL, set_jobs);
  sass_getopt_register_option(parser, 'f', "filter", "Case-sensitive suite-name substring.", false, "TEXT", false, NULL, NULL, set_filter);
  sass_getopt_register_option(parser, 0, "timeout", "Total seconds per suite (default 30; 0 disables).", false, "SECONDS", false, NULL, NULL, set_timeout);
  for (int i = 1; i < argc; ++i) sass_getopt_register_argument(parser, true, "ARG", add_argument);
  for (int i = 1; i < argc; ++i) sass_getopt_parse(parser, argv[i]);
  char* help = cli.help ? sass_getopt_get_help(parser) : NULL;
  sass_delete_getopt(parser);
  if (sass_compiler_get_status(compiler)) {
    const SassError* e = sass_compiler_get_error(compiler);
    std::cerr << (e && sass_error_get_formatted(e) ? sass_error_get_formatted(e) : "invalid options\n");
    if (help) sass_free_c_string(help);
    sass_delete_compiler(compiler); return 2;
  }
  sass_delete_compiler(compiler); options = NULL;
  if (cli.help) {
    std::cout << "usage: test-native [OPTIONS]\n"
      << "       test-native [OPTIONS] BUILD-DIR FIXTURE-DIR WRAP EXT COMPILER RUNTIME-DIR PLUGIN-EXT SUITE...\n\n"
      << "Without positional arguments, read test-native.manifest beside the executable.\n"
      << "Build all suites first with make; run independent aggregates in separate build directories.\n"
      << "Logs and suite working directories are written under the runner's build directory.\n"
      << "The positional form overrides the manifest; EXT is .exe or none, WRAP is yes or no,\n"
      << "and COMPILER and RUNTIME-DIR may be - when runtime setup is unnecessary.\n\n";
    if (help) { std::cout << help; sass_free_c_string(help); }
    return 0;
  }
  char* end = NULL; long jobs = std::strtol(cli.jobs.c_str(), &end, 10);
  if (cli.jobs.empty() || *end || jobs < 1 || jobs > 256) { std::cerr << "--jobs must be an integer from 1 to 256\n"; return 2; }
  errno = 0;
  long timeout = std::strtol(cli.timeout.c_str(), &end, 10);
  if (cli.timeout.empty() || cli.timeout.find_first_not_of("0123456789") != std::string::npos ||
      *end || errno == ERANGE || timeout < 0 || timeout > (std::numeric_limits<int>::max)()) {
    std::cerr << "--timeout must be a non-negative integer number of seconds (0 disables; maximum "
              << (std::numeric_limits<int>::max)() << ")\n"; return 2;
  }
  if (cli.arguments.empty() && !load_manifest(argv[0], cli.arguments)) {
    std::cerr << "cannot read test-native.manifest beside runner; build suites first\n"; return 2;
  }
  if (cli.arguments.size() < 8) { std::cerr << "expected build, fixture, wrap, extension, compiler, runtime directory, plugin extension and suite names\n"; return 2; }
  const std::string build = absolute_path(cli.arguments[0]), fixtures = absolute_path(cli.arguments[1]);
  const std::string wrap = cli.arguments[2], ext = cli.arguments[3] == "none" ? "" : cli.arguments[3];
  if (build.empty() || fixtures.empty()) { std::cerr << "cannot resolve build or fixture directory\n"; return 2; }
  const std::string log_dir = build + "/runner-logs", run_dir = build + "/run";
  if (wrap != "yes" && wrap != "no") { std::cerr << "wrap must be yes or no\n"; return 2; }
#ifdef _WIN32
  const std::string runtime = cli.arguments[5] == "-" ? "-" : absolute_path(cli.arguments[5]);
  if (runtime.empty() || !runtime_path(cli.arguments[4], runtime)) { std::cerr << "cannot configure test runtime PATH\n"; return 2; }
#endif
  if (!directory(log_dir) || !directory(run_dir)) { std::cerr << "cannot create runner directories\n"; return 2; }
  std::vector<std::string> suites;
  std::set<std::string> seen;
  for (size_t i = 7; i < cli.arguments.size(); ++i) {
    const std::string& suite = cli.arguments[i];
    if (suite.empty() || suite.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos || !seen.insert(suite).second) {
      std::cerr << "invalid or duplicate suite name: " << suite << "\n"; return 2;
    }
    if (suite.find(cli.filter) != std::string::npos) suites.push_back(suite);
  }
  if (suites.empty()) { std::cerr << "no suites matched filter\n"; return 1; }
  std::vector<Result> results(suites.size());
  std::vector<std::string> active(static_cast<size_t>(jobs));
  std::mutex mutex; std::condition_variable changed;
  size_t next = 0, done = 0, failed = 0, previous_width = 0;
  bool finished = false;
#ifdef _WIN32
  bool terminal = _isatty(_fileno(stdout)) != 0;
#else
  bool terminal = isatty(fileno(stdout)) != 0;
#endif
  const auto draw = [&](const std::string& current, Clock::duration elapsed, bool final) {
    size_t width = progress_width(Terminal::getColumns());
    std::string line = progress_line(done, suites.size(), failed, elapsed_text(elapsed, 1), current, width,
      final ? ' ' : progress_spinner(elapsed));
    std::cout << "\r" << line << std::string((std::min)(previous_width, width) > line.size() ? (std::min)(previous_width, width) - line.size() : 0, ' ') << std::flush;
    previous_width = line.size();
  };
  std::thread progress;
  std::vector<std::thread> workers;
  bool launch_error = false;
  try {
    workers.reserve((std::min)(active.size(), suites.size()));
    if (terminal && !cli.verbose) progress = std::thread([&]() {
      std::unique_lock<std::mutex> lock(mutex);
      while (!changed.wait_for(lock, std::chrono::milliseconds(100), [&]() { return finished; })) {
        std::string current;
        for (size_t i = 0; i < active.size(); ++i) if (!active[i].empty()) { current = active[i]; break; }
        draw(current, Clock::now() - started, false);
      }
    });
    for (size_t worker = 0; worker < active.size() && worker < suites.size(); ++worker) workers.push_back(std::thread([&, worker]() {
      for (;;) {
        size_t index;
        { std::lock_guard<std::mutex> lock(mutex); if (next == suites.size()) break; index = next++; active[worker] = suites[index]; }
        const std::string log = log_dir + "/" + suites[index] + ".log";
        Result& result = results[index];
        const std::string suite = suites[index], cwd = run_dir + "/" + suite;
        const Deadline deadline(static_cast<int>(timeout));
        if (suite == "test_json_library" && wrap == "no") {
          result.status = 0;
          result.output = "[SUITE SKIP] test_json_library: GNU linker allocation wrapping disabled or unavailable, TEST_WRAP=no\n";
        } else if (suite == "test_harness") {
          if (!directory(cwd)) {
            result.status = 1;
            result.output = "native runner: cannot prepare harness directory " + cwd + "\n";
          } else {
            result.status = harness(build, ext, cwd, result.output, deadline);
          }
        } else if (!directory(cwd) || !copy_tree(fixtures, cwd + "/module-comment-fixtures")) {
          result.status = 1;
          result.output = "native runner: cannot prepare fixtures in " + cwd + "\n";
        } else {
          std::vector<std::string> args;
          if (suite == "test_plugin_loading") {
            args.push_back(build + "/plugin-fixtures/fixture." + cli.arguments[6]);
            args.push_back(build + "/plugin-fixtures/no-version." + cli.arguments[6]);
          }
          const std::string exe = build + "/" + suite + ext, child_log = cwd + "/output.log";
          std::string diagnostics;
          int status = execute(exe, args, cwd, child_log, deadline, diagnostics);
          if (status == 0 && suite == "test_api_995") {
            args.clear(); args.push_back("--pwd-only");
            status = execute(exe, args, cwd, child_log, deadline, diagnostics, true);
          }
          std::string data;
          result.output = "[SUITE RUN] " + suite + "\n";
          if (!read_file(child_log, data)) {
            if (status != timeout_status) status = -1;
            result.output += "native runner: cannot read " + child_log + "\n";
          }
          else result.output += data;
          if (!result.output.empty() && result.output[result.output.size() - 1] != '\n') result.output += "\n";
          result.output += diagnostics;
          if (status == -1) result.output += "native runner: unable to launch or wait for " + exe + "\n";
          if (status == 77) result.output += "[SUITE SKIP] " + suite + "\n";
          else if (status != 0 && status != timeout_status) result.output += "[SUITE FAIL] " + suite + "\n";
          else if (status == 0) result.output += "[SUITE PASS] " + suite + "\n";
          result.status = status == 77 ? 0 : status;
        }
        if (result.status == timeout_status) {
          if (!result.output.empty() && result.output[result.output.size() - 1] != '\n') result.output += "\n";
          result.output += "native runner: suite " + suite + " timed out after " + cli.timeout + " seconds\n[SUITE FAIL] " + suite + "\n";
        }
        if (result.status == 0) result.skip = skip_line(result.output, suite);
        std::ofstream saved(log.c_str(), std::ios::binary | std::ios::trunc);
        saved << result.output; saved.close();
        if (!saved) { result.status = -1; result.output += "native runner: unable to write suite log: " + log + "\n"; }
        { std::lock_guard<std::mutex> lock(mutex); active[worker].clear(); ++done; if (result.status != 0) ++failed; }
      }
    }));
  } catch (const std::exception& e) { std::cerr << "cannot launch runner thread: " << e.what() << "\n"; launch_error = true; }
  for (size_t i = 0; i < workers.size(); ++i) workers[i].join();
  { std::lock_guard<std::mutex> lock(mutex); finished = true; }
  changed.notify_one(); if (progress.joinable()) progress.join();
  Clock::duration elapsed = Clock::now() - started;
  if (terminal && !cli.verbose) { draw(average_text(elapsed, done, "suite"), elapsed, true); std::cout << "\n"; }
  size_t passed = 0, skipped = 0;
  for (size_t i = 0; i < suites.size(); ++i) {
    const Result& r = results[i];
    if (r.status == 0 && !r.skip.empty()) ++skipped; else if (r.status == 0) ++passed;
    if (cli.verbose || r.status != 0) {
      std::cout << "[SUITE " << (r.status != 0 ? "FAIL" : r.skip.empty() ? "PASS" : "SKIP") << "] " << suites[i] << "\n";
      std::cout << r.output << (r.output.empty() || r.output[r.output.size() - 1] == '\n' ? "" : "\n");
    } else if (!r.skip.empty()) std::cout << r.skip << "\n";
  }
  size_t failures = suites.size() - passed - skipped;
  std::cout << "suites=" << suites.size() << " pass=" << passed << " fail=" << failures << " skip=" << skipped << "\n"
            << "elapsed=" << elapsed_text(elapsed, 3) << "\n";
  return failures || launch_error ? 1 : 0;
}
