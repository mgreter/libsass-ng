#define main sass_spec_runner_entry
#include "../utils/sass_spec.cpp"
#undef main

static SassVfsStatus ADDCALL load_test_string(void* cookie, SassVfsBuffer* buffer)
{
  const std::string* value = static_cast<const std::string*>(cookie);
  buffer->bytes = static_cast<char*>(sass_alloc_memory(value->empty() ? 1 : value->size()));
  if (!buffer->bytes) return SASS_VFS_OUT_OF_MEMORY;
  std::memcpy(buffer->bytes, value->data(), value->size());
  buffer->length = value->size(); buffer->release = NULL; buffer->release_cookie = NULL;
  return SASS_VFS_OK;
}
static void escaped_css_mismatch_is_not_hidden()
{
  const std::string root = absolute_path(".");
  std::string input = "a {x: \"a\\\\b\"}\n";
  std::string expected = "a {\n  x: \"a//b\";\n}\n";
  SassVfs* vfs = sass_vfs_create();
  assert(vfs && sass_vfs_set_byte_limit(vfs, 0) == SASS_VFS_OK && sass_vfs_set_file_limit(vfs, 0) == SASS_VFS_OK);
  assert(sass_vfs_register(vfs, (root + "/negative/input.scss").c_str(), &input, load_test_string) == SASS_VFS_OK);
  assert(sass_vfs_register(vfs, (root + "/negative/output.css").c_str(), &expected, load_test_string) == SASS_VFS_OK);
  Archive archive; archive.hrx = NULL; archive.path = "negative"; archive.physical_dir = ".";
  Case test; test.archive = &archive; test.input = "input.scss";
  Result result = run_case(test, root, vfs);
  sass_vfs_delete(vfs);
  assert(result.kind == Result::FAIL);
  assert(result.detail.find("CSS mismatch") != std::string::npos);
  assert(result.detail.find("a//b") != std::string::npos);
  assert(result.detail.find("a\\\\b") != std::string::npos);
}

static void diagnostic_normalization_preserves_escapes()
{
  const std::string original = "C:\\work\\root\\input.scss: a\\b\r\nD:\\other\\input.scss\n";
  const std::string expected = "/sass/spec/example\\input.scss: a\\b\nD:\\other\\input.scss";
  assert(normalized_diagnostic(original, "C:/work/root", "/sass/spec/example") == expected);
  assert(normalized_text("a\\b\r\n") != normalized_text("a/b\n"));
  assert(normalized_diagnostic("C:/work/rooted/a", "C:/work/root", "/spec") == "C:/work/rooted/a");
  assert(normalized_diagnostic("differentC:/work/root/a", "C:/work/root", "/spec") == "differentC:/work/root/a");
}

static void spec_categories()
{
  Archive archive; archive.hrx = NULL;
  Case test; test.archive = &archive; test.dir = "nested";
  archive.files["nested/output.css"] = "";
  assert(spec_category(test) == REGULAR_SPEC);
  archive.files["nested/warning"] = "warning text";
  assert(spec_category(test) == WARNING_SPEC);
  archive.files["nested/warning-libsass"] = "\r\n";
  assert(spec_category(test) == REGULAR_SPEC);
  archive.files["nested/error-libsass"] = "error text";
  assert(spec_category(test) == ERROR_SPEC);
  archive.files["nested/output-libsass.css"] = "";
  assert(spec_category(test) == REGULAR_SPEC);
  archive.files.clear();
  archive.files["nested/error"] = "error text";
  archive.files["nested/warning"] = "warning before error";
  assert(spec_category(test) == ERROR_SPEC);
}

static void end_version_is_unsupported()
{
  Options opt;
  std::string error;
  assert(!options(":end_version: 3.2\n", opt, error));
  assert(error == "unsupported option: end_version");
  error.clear();
  assert(options(":start_version: 3.5\n", opt, error));
  assert(opt.version_skip);
  assert(options(":ignore_for: [libsass]\n:start_version: 3.2\n", opt, error));
  assert(!opt.version_skip && opt.skip);
}

static void metadata_yaml_values()
{
  Options opt;
  std::string error;
  assert(options(":todo: [dart-sass] # libsass\n:ignore_for:\n  - LibSass # libsass\n:warning_todo: [LIBSASS]\n:precision: 8 # libsass\n:output_style: 'compressed' # comment\n", opt, error));
  assert(!opt.todo && !opt.skip && !opt.warning_todo);
  assert(opt.precision == 8 && opt.style == SASS_STYLE_COMPRESSED);
  assert(options(":todo: [\"x,libsass\", other]\n:ignore_for:\n  - 'a#libsass' # comment\n:warning_todo: [foo-libsass-bar]\n", opt, error));
  assert(opt.todo && opt.skip && opt.warning_todo);
  Options quoted;
  assert(options(":todo: ['lib''sass', \"lib\\\"sass\", 'dart#libsass']\n", quoted, error));
  assert(quoted.todo);
  Options escaped;
  assert(options(":todo: [\"lib\\u0073ass\"]\n:warning_todo: [\"lib\\x73ass\"]\n", escaped, error));
  assert(escaped.todo && escaped.warning_todo);
  Options empty;
  assert(options(":todo: [] # libsass\n:warning_todo: [dart-sass,]\n", empty, error));
  assert(!empty.todo && !empty.warning_todo);
  assert(!options(":todo: [dart-sass, [libsass]]\n", empty, error));
  assert(!options(":todo: [\"lib\\qass\"]\n", empty, error));
  assert(!options(":todo: [dart-sass,,libsass]\n", empty, error));
  assert(!options(":todo: [dart-sass: libsass]\n", empty, error));
  assert(!options(":todo: [123]\n", empty, error));
  assert(options(":todo: ['123libsass']\n", empty, error));
  assert(empty.todo);
}

static void progress_formatting()
{
  assert(progress_width(80) == 79);
  assert(progress_width(100) == 79);
  assert(progress_width(40) == 39);
  assert(progress_width(0) == 79);
  assert(progress_width(1) == 0);
  assert(average_text(std::chrono::milliseconds(1000), 4) == "avg=250.000ms/spec");
  assert(average_text(std::chrono::milliseconds(1000), 0) == "avg=n/a");
  const std::string final_line = progress_line(100, 100, 0, "1.0s",
    average_text(std::chrono::milliseconds(1000), 100), 79);
  assert(final_line.find("avg=10.000ms/spec") != std::string::npos);
  assert(elapsed_text(std::chrono::milliseconds(1234), 3) == "1.234s");
  assert(elapsed_text(std::chrono::milliseconds(1234), 1) == "1.2s");
  assert(progress_line(1, 5, 0, "1.2s", "color/alpha", 60) == "| 1/5     1.2s  fail=0  color/alpha");
  assert(progress_line(1, 5, 2, "1.2s", "color/alpha", 60) == "| 1/5     1.2s  fail=2  color/alpha");
  assert(progress_spinner(std::chrono::milliseconds(0)) == '|');
  assert(progress_spinner(std::chrono::milliseconds(99)) == '|');
  assert(progress_spinner(std::chrono::milliseconds(100)) == '/');
  assert(progress_spinner(std::chrono::milliseconds(200)) == '-');
  assert(progress_spinner(std::chrono::milliseconds(300)) == '\\');
  assert(progress_spinner(std::chrono::milliseconds(400)) == '|');
  assert(progress_line(1, 5, 0, "1.2s", "active", 60, '/')[0] == '/');
  assert(progress_line(5, 5, 0, "1.2s", "avg=240.000ms/spec", 60, ' ').substr(0, 2) == "  ");
  const std::string early = progress_line(9, 100, 0, "9.9s", "active", 60);
  const std::string later = progress_line(100, 100, 10, "1000.0s", "active", 60);
  assert(early.substr(0, 9) == "|   9/100");
  assert(later.substr(0, 9) == "| 100/100");
  assert(early.find("fail=") == later.find("fail="));
  assert(early.find("fail=0    active") != std::string::npos);
  assert(later.find("fail=10   active") != std::string::npos);
  assert(early.find("active") == later.find("active"));
  assert(early.size() == later.size());
  const std::string name = "core_functions/color/very_long_archive_name.hrx:invalid_argument";
  for (short columns = 1; columns <= 200; ++columns) {
    const size_t width = progress_width(columns);
    const std::string line = progress_line(1000000, 1000000, 1000000, "123456.7s", name, width);
    assert(line.size() <= width && line.size() <= 79);
  }
  const std::string shortened = progress_line(10, 100, 0, "1.2s", name, 56);
  assert(shortened.size() == 56 && shortened.find("...") != std::string::npos);
  assert(shortened.substr(shortened.size() - 16) == "invalid_argument");
  assert(shorten_progress("bad\r\n\t\033name", 60) == "bad????name");
}

static std::string test_executable;

FILE* open_binary(const std::string& path, bool write) {
#ifdef _WIN32
  std::wstring name = hrx_fs::wide(path);
  return name.empty() ? NULL : _wfopen(name.c_str(), write ? L"wb" : L"rb");
#else
  return std::fopen(path.c_str(), write ? "wb" : "rb");
#endif
}
static void cli_file(std::vector<hrx_fs::CreatedPath>& created, const std::string& path, const char* text)
{
  int fd = hrx_fs::create_file(path);
  assert(fd >= 0);
  created.push_back(hrx_fs::CreatedPath{path, false});
  assert(hrx_fs::close_fd(fd) == 0);
  FILE* f = open_binary(path, true);
  assert(f != NULL);
  assert(std::fwrite(text, 1, std::strlen(text), f) == std::strlen(text));
  assert(std::fclose(f) == 0);
}

static int cli_run(const std::string& args, std::string& output)
{
  const std::string log = "runner-cli-output.txt";
  assert(file_exists(log) == 0);
  std::string command = "\"" + test_executable + "\" --cli-test " + args + " > " + log + " 2>&1";
#ifdef _WIN32
  command = "\"" + command + "\"";
#endif
  int status = std::system(command.c_str());
  assert(read_file(log, output));
  assert(std::remove(log.c_str()) == 0);
  return status;
}

static void test_worker_mode(const char* mode)
{
#ifdef _WIN32
  _putenv_s("SASS_SPEC_TEST_WORKER", mode);
#else
  if (*mode) setenv("SASS_SPEC_TEST_WORKER", mode, 1);
  else unsetenv("SASS_SPEC_TEST_WORKER");
#endif
}

static int fake_worker(const std::string& mode)
{
#ifdef _WIN32
  _setmode(_fileno(stdout), _O_BINARY);
#endif
  if (mode == "slow") {
    if (!write_number(stdout, 0) || !write_number(stdout, CASE_STARTED) ||
        !write_string(stdout, "") || std::fflush(stdout) != 0) return 1;
    std::this_thread::sleep_for(std::chrono::milliseconds(1500));
    return write_number(stdout, 0) && write_number(stdout, Result::PASS) &&
      write_string(stdout, "") && std::fflush(stdout) == 0 ? 0 : 1;
  }
  if (mode == "large") {
    std::string detail(1024 * 1024, 'x');
    return write_number(stdout, 0) && write_number(stdout, Result::FAIL) &&
      write_string(stdout, detail) && std::fflush(stdout) == 0 ? 0 : 1;
  }
  if (!write_number(stdout, 0) || !write_number(stdout, Result::PASS) ||
      !write_string(stdout, "") || std::fflush(stdout) != 0) return 1;
  if (mode == "crash") return 3;
  if (mode == "duplicate-start" || mode == "unfinished-start") {
    write_number(stdout, 1); write_number(stdout, CASE_STARTED); write_string(stdout, "");
    write_number(stdout, mode == "duplicate-start" ? 1 : 2);
    write_number(stdout, mode == "duplicate-start" ? CASE_STARTED : Result::PASS);
    write_string(stdout, ""); std::fflush(stdout); return 0;
  }
  if (mode == "truncated") { write_number(stdout, 1); std::fflush(stdout); return 0; }
  if (mode == "oversized") {
    write_number(stdout, 1); write_number(stdout, Result::FAIL);
    write_number(stdout, 64u * 1024u * 1024u + 1); std::fflush(stdout); return 0;
  }
  if (mode == "invalid-index") {
    write_number(stdout, 999999); write_number(stdout, Result::PASS); write_string(stdout, ""); std::fflush(stdout); return 0;
  }
  if (mode == "duplicate") {
    write_number(stdout, 0); write_number(stdout, Result::PASS); write_string(stdout, ""); std::fflush(stdout); return 0;
  }
  return 1;
}

static void cli_subprocess_output()
{
  std::vector<hrx_fs::CreatedPath> created;
  const std::string root = "runner-cli-fixture";
  assert(hrx_fs::create_dir(root) == 0);
  created.push_back(hrx_fs::CreatedPath{root, true});
  const char* dirs[] = { "good", "bad", "-dash" };
  for (size_t i = 0; i < 3; ++i) {
    std::string dir = root + "/" + dirs[i];
    assert(hrx_fs::create_dir(dir) == 0);
    created.push_back(hrx_fs::CreatedPath{dir, true});
    cli_file(created, dir + "/input.scss", "a {b: c}\n");
    cli_file(created, dir + "/output.css", i == 1 ? "wrong\n" : "a {\n  b: c;\n}\n");
  }
  std::string out;
  assert(cli_run("--help", out) == 0 && out.find("usage: sass-spec ") != std::string::npos);
  assert(out.find("--work-dir") == std::string::npos);
  assert(out.find("Perl") == std::string::npos && out.find("perl") == std::string::npos);
  const std::string help_output = normalized_text(out);
  assert(help_output.find("Selection:\n  [PATH ...]") != std::string::npos);
  assert(help_output.find("--filter TEXT matches a case-sensitive substring of the full spec test name.") != std::string::npos);
  assert(help_output.find("[PATH ... | FILTER]") == std::string::npos);
  assert(help_output.find("Root defaults to ./sass-spec/spec, or $SASS_SPEC_PATH/spec if set.") != std::string::npos);
  assert(help_output.find("Examples:\n  Run all cases, including todos, with 24 workers:\n"
    "    sass-spec --run-todo -j24\n"
    "  Run a directory and an archive:\n"
    "    sass-spec directives/import core_functions/color/alpha.hrx\n"
    "  Filter cases within the color directory:\n"
    "    sass-spec --filter \"alpha\" core_functions/color\n"
    "  Probe todos matching a filter across the entire root:\n"
    "    sass-spec --probe-todo --filter=\"precision\"") != std::string::npos);
  assert(help_output.find("quotes are handled") == std::string::npos);
  assert(cli_run("--unknown", out) != 0 && out.find("unrecognized option") != std::string::npos);
  assert(cli_run("--work-dir=runner-cli-work", out) != 0 && out.find("unrecognized option") != std::string::npos);
  assert(cli_run("-w runner-cli-work", out) != 0 && out.find("unrecognized option") != std::string::npos);
  assert(file_exists("runner-cli-work") == 0);
  assert(cli_run("--jobs", out) != 0 && out.find("requires an argument") != std::string::npos);
  assert(cli_run("--jobs=0", out) != 0 && out.find("1 to 256") != std::string::npos);
  const std::string common = "--root=runner-cli-fixture ";
  assert(cli_run(common + "--jobs=2", out) != 0);
  assert(out.find("FAIL bad: CSS mismatch") != std::string::npos);
  assert(out.find("PASS ") == std::string::npos && normalized_text(out).find('\r') == std::string::npos);
  assert(out.find("cases=3 pass=2 fail=1") != std::string::npos);
  assert(cli_run("-r runner-cli-fixture -j 1 -v -- -dash", out) == 0);
  assert(out.find("PASS -dash") != std::string::npos && normalized_text(out).find('\r') == std::string::npos);
  assert(cli_run(common + "--filter=good", out) == 0 && out.find("cases=1 pass=1") != std::string::npos);
  assert(cli_run(common + "--filter=GOOD", out) != 0);
  assert(out.find("cases=0") != std::string::npos);
  assert(cli_run(common + "--filter \"good\"", out) == 0 && out.find("cases=1 pass=1") != std::string::npos);
  assert(cli_run(common + "--filter=\"good\"", out) == 0 && out.find("cases=1 pass=1") != std::string::npos);
  assert(cli_run(common + "good", out) == 0 && out.find("cases=1 pass=1") != std::string::npos);
  assert(cli_run(common + "ood", out) != 0 && out.find("not an archive or directory: ood") != std::string::npos);
  assert(cli_run(common + "--filter ood", out) == 0 && out.find("cases=1 pass=1") != std::string::npos);
  assert(cli_run(common + "--filter good good", out) == 0 && out.find("cases=1 pass=1") != std::string::npos);
  assert(cli_run(common + "--filter good ood", out) != 0 && out.find("not an archive or directory: ood") != std::string::npos);
  assert(cli_run(common + "-f good", out) == 0 && out.find("cases=1 pass=1") != std::string::npos);
  assert(cli_run("-rrunner-cli-fixture -j24 -fgood", out) == 0);
  assert(out.find("cases=1 pass=1") != std::string::npos);
  assert(cli_run("-rrunner-cli-fixture -vj2 -fgood", out) == 0);
  assert(out.find("PASS good") != std::string::npos);
  const size_t elapsed = out.rfind(" elapsed=");
  assert(elapsed != std::string::npos);
  const char* timing = out.c_str() + elapsed + 9;
  char* timing_end = NULL;
  assert(std::strtod(timing, &timing_end) >= 0 && timing_end != timing);
  assert(normalized_text(timing_end) == "s");
  assert(out.find("peak-workers=") == std::string::npos);
  assert(out.find("avg=") == std::string::npos);
  assert(normalized_text(out).find("todo=0\nregular=1 warnings=0 errors=0") != std::string::npos);
  const std::string attached_output = out.substr(0, elapsed);
  assert(cli_run(common + "--verbose --jobs=2 --filter=good", out) == 0);
  assert(out.substr(0, out.rfind(" elapsed=")) == attached_output);
  assert(cli_run(common + "-vj 2 -fgood", out) == 0 && out.find("PASS good") != std::string::npos);
  assert(cli_run(common + "-j=2 -fgood", out) == 0 && out.find("cases=1 pass=1") != std::string::npos);
  assert(cli_run("-vh", out) == 0 && out.find("usage: sass-spec") != std::string::npos);
  assert(cli_run(common + "-j-1", out) != 0 && out.find("1 to 256") != std::string::npos);
  assert(cli_run(common + "-j0", out) != 0 && out.find("1 to 256") != std::string::npos);
  assert(cli_run(common + "-xj24", out) != 0 && out.find("unrecognized option") != std::string::npos);
  assert(cli_run(common + "-j --", out) != 0 && out.find("requires an argument") != std::string::npos);
  assert(cli_run(common + "-v -- -dash", out) == 0 && out.find("PASS -dash") != std::string::npos);
  assert(cli_run(common + "--unpack-once", out) != 0 && out.find("unrecognized option") != std::string::npos);
  const char* broken[] = { "crash", "truncated", "oversized", "duplicate", "invalid-index", "duplicate-start", "unfinished-start" };
  for (size_t i = 0; i < sizeof(broken) / sizeof(broken[0]); ++i) {
    test_worker_mode(broken[i]);
    assert(cli_run(common + "--jobs=1 --verbose", out) != 0);
    assert(out.find("PASS -dash") != std::string::npos);
    assert(out.find("worker did not return a result") != std::string::npos);
    assert(out.find("worker 0 failed") != std::string::npos);
  }
  test_worker_mode("large");
  assert(cli_run(common + "--jobs=1", out) != 0);
  assert(out.find(std::string(1024 * 1024, 'x')) != std::string::npos);
  test_worker_mode("");

  assert(hrx_fs::cleanup(created));
}


static void cli_todo_modes()
{
  std::vector<hrx_fs::CreatedPath> created;
  const std::string root = "runner-todo-fixture";
  assert(hrx_fs::create_dir(root) == 0);
  created.push_back(hrx_fs::CreatedPath{root, true});
  const char* archive =
    "<===> todo-fail/options.yml\n:todo: [libsass]\n"
    "<===> todo-fail/input.scss\na {b: c}\n<===> todo-fail/output.css\nwrong\n"
    "<===> todo-pass/options.yml\n:todo: [libsass]\n"
    "<===> todo-pass/input.scss\na {b: c}\n<===> todo-pass/output.css\na {\n  b: c;\n}\n"
    "<===> ignored/options.yml\n:ignore_for: [libsass]\n:todo: [libsass]\n"
    "<===> ignored/input.scss\na {b: c}\n<===> ignored/output.css\nwrong\n"
    "<===> warning-fail/options.yml\n:warning_todo: [libsass]\n"
    "<===> warning-fail/input.scss\na {b: c}\n<===> warning-fail/output.css\na {\n  b: c;\n}\n<===> warning-fail/warning-libsass\nwrong\n"
    "<===> warning-pass/options.yml\n:warning_todo: [libsass]\n"
    "<===> warning-pass/input.scss\na {b: c}\n<===> warning-pass/output.css\na {\n  b: c;\n}\n"
    "<===> warning-css/options.yml\n:warning_todo: [libsass]\n"
    "<===> warning-css/input.scss\na {b: c}\n<===> warning-css/output.css\nwrong\n"
    "<===> ordinary/input.scss\na {b: c}\n<===> ordinary/output.css\na {\n  b: c;\n}\n"
    "<===> unsupported/options.yml\n:end_version: 3.2\n"
    "<===> unsupported/input.scss\na {b: c}\n<===> unsupported/output.css\nwrong\n";
  cli_file(created, root + "/modes.hrx", archive);
  const std::string common = "--root=runner-todo-fixture --verbose ";
  std::string out;
  for (int jobs = 1; jobs <= 2; ++jobs) {
    const std::string j = jobs == 1 ? "-j1 " : "-j2 ";
    assert(cli_run(common + j, out) != 0);
    assert(out.find("TODO modes.hrx:todo-fail") != std::string::npos);
    assert(out.find("TODO modes.hrx:todo-pass") != std::string::npos);
    assert(out.find("SKIP modes.hrx:ignored") != std::string::npos);
    assert(out.find("cases=8 pass=3 fail=1 skip=1 unsupported=1 todo=2") != std::string::npos);
    assert(cli_run(common + j + "--run-todo", out) != 0);
    assert(out.find("cases=8 pass=3 fail=3 skip=1 unsupported=1 todo=0") != std::string::npos);
    assert(cli_run(common + j + "--probe-todo", out) != 0);
    assert(out.find("FAIL modes.hrx:todo-pass: unnecessary todo") != std::string::npos);
    assert(out.find("FAIL modes.hrx:warning-pass: unnecessary todo") != std::string::npos);
    assert(out.find("PASS modes.hrx:warning-css") != std::string::npos);
    assert(out.find("cases=8 pass=3 fail=2 skip=1 unsupported=1 todo=1") != std::string::npos);
  }
  assert(cli_run(common + "--probe-todo --filter=todo-fail", out) == 0);
  assert(out.find("todo=1") != std::string::npos);
  assert(cli_run(common + "--probe-todo --filter=todo-pass", out) != 0);
  assert(cli_run(common + "--run-todo --filter=todo-pass", out) == 0);
  assert(cli_run(common + "--run-todo --filter=todo-fail", out) != 0);
  assert(cli_run(common + "--run-todo --probe-todo", out) != 0 && out.find("conflict") != std::string::npos);
  assert(cli_run(common + "--run-todo=invalid", out) != 0);
  const char* extra =
    "<===> options.yml\n:todo: [libsass]\n"
    "<===> override/input.scss\na {b: c}\n"
    "<===> override/output.css\nwrong\n"
    "<===> override/output-libsass.css\na {\n  b: c;\n}\n"
    "<===> both/options.yml\n:warning_todo: [libsass]\n"
    "<===> both/input.scss\na {b: c}\n<===> both/output.css\nwrong\n"
    "<===> version/options.yml\n:start_version: 3.5\n"
    "<===> version/input.scss\na {b: c}\n<===> version/output.css\nwrong\n"
    "<===> error/input.scss\n@error \"bad\";\n"
    "<===> error/error\nwrong\n"
    "<===> error/error-libsass\nError: \"bad\"\n  ,\n1 | @error \"bad\";\n  | ^^^^^^^^^^^^\n  '\n  input.scss 1:1  root stylesheet\n";
  cli_file(created, root + "/extra.hrx", extra);
  assert(cli_run(common + "--run-todo --filter=extra.hrx:override", out) == 0);
  assert(out.find("PASS extra.hrx:override") != std::string::npos);
  assert(cli_run(common + "--probe-todo --filter=extra.hrx:override", out) != 0);
  assert(out.find("unnecessary todo") != std::string::npos);
  assert(cli_run(common + "--probe-todo --filter=extra.hrx:both", out) == 0);
  assert(out.find("TODO extra.hrx:both") != std::string::npos);
  assert(cli_run(common + "--run-todo --filter=extra.hrx:error", out) == 0);
  assert(out.find("PASS extra.hrx:error") != std::string::npos);
  assert(cli_run(common + "--probe-todo --filter=extra.hrx:error", out) != 0);
  assert(out.find("unnecessary todo") != std::string::npos);
  assert(cli_run(common + "--probe-todo --filter=extra.hrx:version", out) == 0);
  assert(out.find("SKIP extra.hrx:version") != std::string::npos);
  assert(hrx_fs::cleanup(created));
}

static void cli_conflicting_expectations()
{
  std::vector<hrx_fs::CreatedPath> created;
  const std::string root = "runner-conflicts-fixture";
  assert(hrx_fs::create_dir(root) == 0);
  created.push_back(hrx_fs::CreatedPath{root, true});
  const char* archive =
    "<===> canonical/options.yml\n:todo: [libsass]\n"
    "<===> canonical/input.scss\na {b: c}\n<===> canonical/output.css\na { b: c; }\n"
    "<===> canonical/error\nerror\n<===> canonical/output-libsass.css\na {\n  b: c;\n}\n"
    "<===> specific/options.yml\n:warning_todo: [libsass]\n"
    "<===> specific/input.scss\na {b: c}\n<===> specific/output-libsass.css\na {\n  b: c;\n}\n"
    "<===> specific/error-libsass\nerror\n<===> specific/output.css\na {\n  b: c;\n}\n"
    "<===> cross/input.scss\na {b: c}\n<===> cross/error\nerror\n"
    "<===> cross/output-libsass.css\na {\n  b: c;\n}\n";
  cli_file(created, root + "/conflicts.hrx", archive);
  std::string out;
  const std::string common = "--root=runner-conflicts-fixture --verbose ";
  for (int jobs = 1; jobs <= 2; ++jobs) {
    const std::string j = jobs == 1 ? "-j1 " : "-j2 ";
    assert(cli_run(common + j + "--probe-todo", out) != 0);
    assert(out.find("FAIL conflicts.hrx:canonical: conflicting output.css and error") != std::string::npos);
    assert(out.find("FAIL conflicts.hrx:specific: conflicting output-libsass.css and error-libsass") != std::string::npos);
    assert(out.find("PASS conflicts.hrx:cross") != std::string::npos);
    assert(cli_run(common + j + "--run-todo", out) != 0);
    assert(out.find("cases=3 pass=1 fail=2") != std::string::npos);
  }
  assert(cli_run(common + "--filter=canonical", out) == 0);
  assert(out.find("TODO conflicts.hrx:canonical") != std::string::npos);
  assert(hrx_fs::cleanup(created));
}

static void cli_missing_expectations()
{
  std::vector<hrx_fs::CreatedPath> created;
  const std::string root = "runner-missing-fixture";
  assert(hrx_fs::create_dir(root) == 0);
  created.push_back(hrx_fs::CreatedPath{root, true});
  const char* archive =
    "<===> ordinary/input.scss\na {b: c}\n"
    "<===> todo/options.yml\n:todo: [libsass]\n<===> todo/input.scss\na {b: c}\n"
    "<===> warning/options.yml\n:warning_todo: [libsass]\n<===> warning/input.scss\n@error 'bad';\n"
    "<===> both/options.yml\n:todo: [libsass]\n:warning_todo: [libsass]\n<===> both/input.scss\na {b: c}\n";
  cli_file(created, root + "/missing.hrx", archive);
  const std::string common = "--root=runner-missing-fixture --verbose ";
  std::string out;
  for (int jobs = 1; jobs <= 2; ++jobs) {
    const std::string j = jobs == 1 ? "-j1 " : "-j2 ";
    assert(cli_run(common + j, out) != 0);
    assert(out.find("cases=4 pass=0 fail=2 skip=0 unsupported=0 todo=2") != std::string::npos);
    assert(cli_run(common + j + "--run-todo", out) != 0);
    assert(out.find("cases=4 pass=0 fail=4 skip=0 unsupported=0 todo=0") != std::string::npos);
    assert(cli_run(common + j + "--probe-todo", out) != 0);
    assert(out.find("FAIL missing.hrx:ordinary: missing expected output or error") != std::string::npos);
    assert(out.find("TODO missing.hrx:todo") != std::string::npos);
    assert(out.find("TODO missing.hrx:both") != std::string::npos);
    assert(out.find("PASS missing.hrx:warning") != std::string::npos);
    assert(out.find("cases=4 pass=1 fail=1 skip=0 unsupported=0 todo=2") != std::string::npos);
  }
  assert(cli_run(common + "--probe-todo --filter=warning", out) == 0);
  assert(hrx_fs::cleanup(created));
}

static void cli_metadata_values()
{
  std::vector<hrx_fs::CreatedPath> created;
  const std::string root = "runner-metadata-fixture";
  assert(hrx_fs::create_dir(root) == 0);
  created.push_back(hrx_fs::CreatedPath{root, true});
  cli_file(created, root + "/options.yml", ":ignore_for: [dart-sass] # libsass\n:precision: 5 # comment\n");
  const char* archive =
    "<===> options.yml\n:todo:\n  - LibSass # libsass\n:output_style: 'compressed' # comment\n"
    "<===> ordinary/input.scss\na {b: c}\n<===> ordinary/output.css\na{b:c}\n"
    "<===> flagged/options.yml\n:todo: [\"lib\\u0073ass\"]\n"
    "<===> flagged/input.scss\na {b: c}\n<===> flagged/output.css\nwrong\n"
    "<===> mapping/options.yml\n:todo: [dart-sass: libsass]\n"
    "<===> mapping/input.scss\na {b: c}\n<===> mapping/output.css\nwrong\n";
  cli_file(created, root + "/metadata.hrx", archive);
  const std::string common = "--root=runner-metadata-fixture --verbose ";
  std::string out;
  for (int jobs = 1; jobs <= 2; ++jobs) {
    const std::string j = jobs == 1 ? "-j1 " : "-j2 ";
    assert(cli_run(common + j, out) != 0);
    assert(out.find("PASS metadata.hrx:ordinary") != std::string::npos);
    assert(out.find("TODO metadata.hrx:flagged") != std::string::npos);
    assert(out.find("UNSUPPORTED metadata.hrx:mapping") != std::string::npos);
    assert(cli_run(common + j + "--probe-todo --filter=flagged", out) == 0);
    assert(out.find("TODO metadata.hrx:flagged") != std::string::npos);
  }
  assert(hrx_fs::cleanup(created));
}

static void cli_version_override()
{
  std::vector<hrx_fs::CreatedPath> created;
  const std::string root = "runner-version-fixture";
  assert(hrx_fs::create_dir(root) == 0);
  created.push_back(hrx_fs::CreatedPath{root, true});
  const char* archive =
    "<===> options.yml\n:start_version: 3.5\n"
    "<===> inherited/input.scss\na {b: c}\n<===> inherited/output.css\nwrong\n"
    "<===> lower/options.yml\n:start_version: 3.2\n"
    "<===> lower/input.scss\na {b: c}\n<===> lower/output.css\na {\n  b: c;\n}\n"
    "<===> ignored/options.yml\n:ignore_for: [libsass]\n:start_version: 3.2\n"
    "<===> ignored/input.scss\na {b: c}\n<===> ignored/output.css\nwrong\n";
  cli_file(created, root + "/version.hrx", archive);
  std::string out;
  for (int jobs = 1; jobs <= 2; ++jobs) {
    const std::string j = jobs == 1 ? "-j1 " : "-j2 ";
    assert(cli_run("--root=runner-version-fixture --verbose " + j, out) == 0);
    assert(out.find("SKIP version.hrx:inherited") != std::string::npos);
    assert(out.find("SKIP version.hrx:ignored") != std::string::npos);
    assert(out.find("PASS version.hrx:lower") != std::string::npos);
    assert(out.find("cases=3 pass=1 fail=0 skip=2") != std::string::npos);
  }
  assert(hrx_fs::cleanup(created));
}

int main(int argc, char** argv)
{
  if (argc > 1 && std::string(argv[1]) == "--internal-worker") {
    const char* mode = std::getenv("SASS_SPEC_TEST_WORKER");
    return mode && *mode ? fake_worker(mode) : sass_spec_runner_entry(argc, argv);
  }
  if (argc > 1 && std::string(argv[1]) == "--cli-test") { argv[1] = argv[0]; return sass_spec_runner_entry(argc - 1, argv + 1); }
  test_executable = absolute_path(argv[0]);
  TEST_BEGIN();
  TEST_RUN(escaped_css_mismatch_is_not_hidden());
  TEST_RUN(diagnostic_normalization_preserves_escapes());
  TEST_RUN(progress_formatting());
  TEST_RUN(spec_categories());
  TEST_RUN(end_version_is_unsupported());
  TEST_RUN(metadata_yaml_values());
  TEST_RUN(cli_subprocess_output());
  TEST_RUN(cli_todo_modes());
  TEST_RUN(cli_conflicting_expectations());
  TEST_RUN(cli_missing_expectations());
  TEST_RUN(cli_metadata_values());
  TEST_RUN(cli_version_override());
  return TEST_END();
}
